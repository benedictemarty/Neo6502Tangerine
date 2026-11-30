/* SPDX-License-Identifier: EUPL-1.2 */
#include "disks.h"

#include <stdarg.h>
#include <stdio.h>
#include <string.h>

void dk_init(dk_set *d, tandos *card)
{
    memset(d, 0, sizeof *d);
    d->card = card;
}

static void copy(char *dst, const char *src, int n)
{
    int i = 0;
    for (; src[i] && i < n - 1; i++) dst[i] = src[i];
    dst[i] = 0;
}

void dk_eject(dk_set *d, int unit)
{
    dk_unit *u = &d->unit[unit & 7];
    if (d->card) td_eject(d->card, unit & 7);
    neo_file_close(&u->file);
    u->path[0] = 0;
    u->forced_ro = false;
    u->pending = false;
}

void dk_eject_all(dk_set *d)
{
    for (int i = 0; i < TD_UNITS; i++) dk_eject(d, i);
}

bool dk_insert(dk_set *d, int unit, const char *path, bool ro, int spt)
{
    dk_unit *u = &d->unit[unit & 7];
    dk_eject(d, unit);
    u->ro = ro;
    u->spt = spt;
    if (!path || !*path) return false;
    bool rw = !ro && neo_file_open_path(&u->file, path, NEO_READ | NEO_WRITE);
    if (!rw && !neo_file_open_path(&u->file, path, NEO_READ)) return false;
    if (!d->card || !td_insert(d->card, unit & 7, u->file.size, spt, neo_file_read_cb, rw ? neo_file_write_cb : 0, &u->file)) {
        neo_file_close(&u->file);
        return false;
    }
    copy(u->path, path, DK_PATH_MAX);
    u->forced_ro = !ro && !rw;
    return true;
}

bool dk_failed(const dk_set *d, int unit)
{
    return d->card && d->unit[unit & 7].path[0] && d->card->drv[(unit >> 1) & 3].side[unit & 1].failed;
}

const char *dk_name(const dk_set *d, int unit)
{
    const char *p = d->unit[unit & 7].path, *slash = strrchr(p, '/');
    if (slash) return slash + 1;
    return strncmp(p, NEO_NET_PREFIX, sizeof NEO_NET_PREFIX - 1) ? p : p + sizeof NEO_NET_PREFIX - 1;
}

/* ---- MICROTAN.CFG ---- */

/* Début de la valeur de `key` sur une ligne « key=valeur » de `text` (blancs de tête ignorés), ou NULL. */
static const char *find_key(const char *text, const char *key)
{
    size_t k = strlen(key);
    for (const char *line = text; line && *line;) {
        const char *p = line;
        while (*p == ' ' || *p == '\t') p++;
        if (!strncmp(p, key, k) && p[k] == '=') return p + k + 1;
        line = strchr(line, '\n');
        if (line) line++;
    }
    return 0;
}

bool dk_config_value(const char *text, const char *key, char *out, int n)
{
    const char *v = find_key(text, key);
    if (!v) return false;
    int i = 0;
    while (v[i] && v[i] != '\n' && v[i] != '\r' && i < n - 1) { out[i] = v[i]; i++; }
    while (i > 0 && (out[i - 1] == ' ' || out[i - 1] == '\t')) i--;
    out[i] = 0;
    return true;
}

void dk_config_parse(dk_set *d, const char *text)
{
    char key[16], v[DK_PATH_MAX];
    for (int i = 0; i < TD_UNITS; i++) {
        dk_unit *u = &d->unit[i];
        snprintf(key, sizeof key, "unite%d", i);
        if (!dk_config_value(text, key, u->path, DK_PATH_MAX)) u->path[0] = 0;
        snprintf(key, sizeof key, "lecture%d", i);
        u->ro = dk_config_value(text, key, v, sizeof v) && v[0] == '1';
        snprintf(key, sizeof key, "secteurs%d", i);
        u->spt = 0;
        if (dk_config_value(text, key, v, sizeof v) && (!strcmp(v, "9") || !strcmp(v, "10"))) u->spt = v[0] == '9' ? 9 : 10;
    }
    if (!dk_config_value(text, "reseau", d->net, sizeof d->net)) d->net[0] = 0;
    if (!dk_config_value(text, "wifi", d->wifi, sizeof d->wifi)) d->wifi[0] = 0;
    if (!dk_config_value(text, "wifi_mdp", d->wifi_pass, sizeof d->wifi_pass)) d->wifi_pass[0] = 0;
    d->azerty = dk_config_value(text, "clavier", v, sizeof v) && (v[0] == 'a' || v[0] == 'A');
    d->tape_half = dk_config_value(text, "bande", v, sizeof v) && (v[0] == 'd' || v[0] == 'D');
}

static bool own_key(const char *line)
{
    static const char *const keys[] = { "unite", "lecture", "secteurs" };
    while (*line == ' ' || *line == '\t') line++;
    if (!strncmp(line, "clavier=", 8) || !strncmp(line, "bande=", 6)) return true;
    for (int k = 0; k < 3; k++) {
        size_t n = strlen(keys[k]);
        if (!strncmp(line, keys[k], n) && line[n] >= '0' && line[n] <= '7' && line[n + 1] == '=') return true;
    }
    return false;
}

/* Ajoute à out[*len] ; false si le tampon est trop petit. */
static bool put(char *out, int n, int *len, const char *fmt, ...)
{
    va_list ap;
    va_start(ap, fmt);
    int w = vsnprintf(out + *len, (size_t)(n - *len), fmt, ap);
    va_end(ap);
    if (w < 0 || w >= n - *len) return false;
    *len += w;
    return true;
}

int dk_config_format(const dk_set *d, const char *old, char *out, int n)
{
    int len = 0;
#define PUT(...) do { if (!put(out, n, &len, __VA_ARGS__)) return -1; } while (0)
    if (!old || !*old)
        PUT("# Microtan 65 sur Neo6502 : disquettes TANDOS (uniteN = lecteur x 2 + face), reseau=HOTE[:PORT]\n");
    for (const char *line = old; line && *line;) {           /* lignes gardées (réseau compris, non modifié ici) */
        const char *end = strchr(line, '\n');
        int l = end ? (int)(end - line) : (int)strlen(line);
        if (!own_key(line)) PUT("%.*s\n", l, line);
        line = end ? end + 1 : 0;
    }
    if ((!old || !find_key(old, "reseau")) && d->net[0]) PUT("reseau=%s\n", d->net);
    PUT("clavier=%s\n", d->azerty ? "azerty" : "qwerty");
    PUT("bande=%s\n", d->tape_half ? "demi" : "normale");
    for (int i = 0; i < TD_UNITS; i++) {
        const dk_unit *u = &d->unit[i];
        if (!u->path[0]) continue;
        PUT("unite%d=%s\n", i, u->path);
        if (u->ro) PUT("lecture%d=1\n", i);
        if (u->spt) PUT("secteurs%d=%d\n", i, u->spt);
    }
#undef PUT
    return len;
}

static bool find_config(const neo_dirent_t *e, void *user)
{
    if (strlen(e->name) != sizeof DK_CONFIG - 1 || !neo_name_has_ext(e->name, "microtan.cfg")) return true;
    *(bool *)user = true;
    return false;
}

dk_cfg_status dk_config_load(char *text)
{
    neo_file_t f;
    text[0] = 0;
    if (!neo_file_open(&f, NEO_VOL_USB, DK_CONFIG, NEO_READ)) {
        bool present = false;                       /* présent mais impossible à ouvrir : pas « absent » */
        neo_storage_list(NEO_VOL_USB, "/", find_config, &present);
        return present ? DK_CFG_UNREADABLE : DK_CFG_ABSENT;
    }
    bool cut = f.size >= DK_CONFIG_MAX;
    uint32_t n = cut ? DK_CONFIG_MAX - 1 : f.size;
    bool ok = neo_file_read(&f, 0, (uint8_t *)text, n);
    neo_file_close(&f);
    if (!ok || memchr(text, 0, n)) { text[0] = 0; return DK_CFG_UNREADABLE; }
    if (cut) while (n && text[n - 1] != '\n') n--;
    text[n] = 0;
    return cut ? DK_CFG_TOO_LONG : DK_CFG_OK;
}

const char *dk_config_problem(dk_cfg_status s)
{
    if (s == DK_CFG_TOO_LONG) return "MICROTAN.CFG de plus de 1 023 octets : fin ignorée, fichier non réécrit";
    if (s == DK_CFG_UNREADABLE) return "MICROTAN.CFG illisible : réglages non lus, fichier non réécrit";
    return NULL;
}

bool dk_config_write(dk_cfg_status s, const char *out, int len)
{
    if (dk_config_problem(s) || len < 0 || len >= DK_CONFIG_MAX) return false;
    return neo_file_save(NEO_VOL_USB, DK_CONFIG, (const uint8_t *)out, (uint32_t)len);
}

void dk_config_apply(dk_set *d)
{
    for (int i = 0; i < TD_UNITS; i++) {
        dk_unit *u = &d->unit[i];
        u->pending = u->path[0] != 0;
    }
    dk_retry_pending(d);
}

int dk_retry_pending(dk_set *d)
{
    int n = 0;
    for (int i = 0; i < TD_UNITS; i++) {
        dk_unit *u = &d->unit[i];
        if (!u->pending) continue;
        char path[DK_PATH_MAX];
        memcpy(path, u->path, sizeof path);
        bool ro = u->ro;
        int spt = u->spt;
        if (dk_insert(d, i, path, ro, spt)) { n++; continue; }
        copy(u->path, path, DK_PATH_MAX);       /* gardée pour un essai suivant */
        u->ro = ro;
        u->spt = spt;
        u->pending = true;
    }
    return n;
}

int dk_suspend_volume(dk_set *d, int vol)
{
    int n = 0;
    for (int i = 0; i < TD_UNITS; i++) {
        dk_unit *u = &d->unit[i];
        int v;
        if (!u->path[0] || u->pending) continue;
        neo_storage_split(u->path, &v);
        if (v != vol) continue;
        if (d->card) td_eject(d->card, i);
        neo_file_close(&u->file);
        u->forced_ro = false;
        u->pending = true;
        n++;
    }
    return n;
}
