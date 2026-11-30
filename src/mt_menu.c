/* SPDX-License-Identifier: EUPL-1.2 */
#include "mt_menu.h"
#include "osd/osd_panel.h"

#include <stdio.h>
#include <string.h>

/* Entrées de la page principale */
enum { IT_UNIT, IT_GAMES, IT_RESCAN, IT_RESET, IT_RESUME, IT_TAPE_PLAY, IT_TAPE_REC, IT_KEYBOARD, IT_GAME_FILES, IT_NET, IT_TAPE_SPEED, IT_KINDS };
#define IT_MAX (TD_UNITS + IT_KINDS - 1)     /* une par unité, plus une de chaque autre genre */

typedef struct { int kind, unit; } item;

static int main_items(const mt_menu *m, item *it)
{
    int n = 0;
    if (m->disks)
        for (int u = 0; u < TD_UNITS; u++) it[n++] = (item){ IT_UNIT, u };
    if (m->tape) {
        it[n++] = (item){ IT_TAPE_PLAY, 0 };
        it[n++] = (item){ IT_TAPE_REC, 0 };
        it[n++] = (item){ IT_TAPE_SPEED, 0 };
    }
    if (m->ngames) it[n++] = (item){ IT_GAMES, 0 };
    it[n++] = (item){ IT_GAME_FILES, 0 };
    it[n++] = (item){ IT_NET, 0 };
    if (m->keyboard) it[n++] = (item){ IT_KEYBOARD, 0 };
    it[n++] = (item){ IT_RESCAN, 0 };
    it[n++] = (item){ IT_RESET, 0 };
    it[n++] = (item){ IT_RESUME, 0 };
    return n;
}

void mm_init(mt_menu *m)
{
    memset(m, 0, sizeof *m);
    m->title = "MICROTAN 65";
}

void mm_open(mt_menu *m)
{
    m->page = MM_PAGE_MAIN;
    item it[IT_MAX];
    int n = main_items(m, it);
    if (m->cursor >= n) m->cursor = 0;
}

void mm_message(mt_menu *m, bool error, const char *text)
{
    snprintf(m->message, sizeof m->message, "%s", text);
    m->error = error;
}

/* ---- Fichiers ---- */

static char lower(char c) { return c >= 'A' && c <= 'Z' ? (char)(c + 32) : c; }

static bool has_ext(const char *name, const char *ext)
{
    size_t n = strlen(name);
    if (n < 5 || name[n - 4] != '.') return false;
    for (int i = 0; i < 3; i++) if (lower(name[n - 3 + i]) != ext[i]) return false;
    return true;
}

static bool is_wanted(const char *name, int kind)
{
    if (kind == MM_SCAN_WAV) return has_ext(name, "wav") || has_ext(name, "tap") || has_ext(name, "hex");
    if (kind == MM_SCAN_GAME) return has_ext(name, "m65") || has_ext(name, "dmp");
    return has_ext(name, "img") || has_ext(name, "dsk");
}

static int name_cmp(const char *a, const char *b)
{
    for (; *a && lower(*a) == lower(*b); a++, b++) {}
    return (unsigned char)lower(*a) - (unsigned char)lower(*b);
}

typedef struct { mt_menu *m; const char *prefix; int first; int kind; } scan_ctx;

static bool scan_entry(const neo_dirent_t *e, void *user)
{
    scan_ctx *c = user;
    mt_menu *m = c->m;
    if (e->dir || e->hidden || !is_wanted(e->name, c->kind) || m->nfiles >= MM_FILES) return m->nfiles < MM_FILES;
    mm_file f;
    snprintf(f.name, sizeof f.name, "%s%s", c->prefix, e->name);
    f.size = e->size;
    int i = m->nfiles++;                     /* tri par insertion, à l'intérieur du volume */
    while (i > c->first && name_cmp(m->files[i - 1].name + strlen(c->prefix), e->name) > 0) {
        m->files[i] = m->files[i - 1];
        i--;
    }
    m->files[i] = f;
    return true;
}

int mm_scan(mt_menu *m)
{
    return mm_scan_kind(m, MM_SCAN_DISK);
}

int mm_scan_kind(mt_menu *m, int kind)
{
    m->nfiles = 0;
    scan_ctx c = { m, "", 0, kind };
    m->usb = neo_storage_ready(NEO_VOL_USB);
    if (m->usb) neo_storage_list(NEO_VOL_USB, "/", scan_entry, &c);
    m->net = neo_storage_ready(NEO_VOL_NET);
    if (m->net) {
        c.prefix = NEO_NET_PREFIX "/";
        c.first = m->nfiles;
        neo_storage_list(NEO_VOL_NET, "/", scan_entry, &c);
    }
    return m->nfiles;
}

/* Nom affiché d'un chemin : sans « net:/ » */
static const char *short_name(const char *path)
{
    size_t n = sizeof NEO_NET_PREFIX - 1;
    if (!strncmp(path, NEO_NET_PREFIX, n)) path += n;
    if (*path == '/') path++;
    return path;
}

/* ---- Touches ---- */

static int list_len(const mt_menu *m)
{
    if (m->page == MM_PAGE_BROWSE) return m->nfiles + 1;      /* + « éjecter » */
    if (m->page == MM_PAGE_GAMES) return m->ngames;
    item it[IT_MAX];
    return main_items(m, it);
}

static void clamp_scroll(mt_menu *m)
{
    if (m->cursor < m->scroll) m->scroll = m->cursor;
    if (m->cursor >= m->scroll + MM_VISIBLE) m->scroll = m->cursor - MM_VISIBLE + 1;
    if (m->scroll < 0) m->scroll = 0;
}

static void move(mt_menu *m, int key)
{
    int n = list_len(m);
    if (!n) return;
    switch (key) {
    case MM_KEY_UP:   m->cursor = (m->cursor + n - 1) % n; break;
    case MM_KEY_DOWN: m->cursor = (m->cursor + 1) % n; break;
    case MM_KEY_PGUP: m->cursor = m->cursor > MM_VISIBLE ? m->cursor - MM_VISIBLE : 0; break;
    case MM_KEY_PGDN: m->cursor = m->cursor + MM_VISIBLE < n ? m->cursor + MM_VISIBLE : n - 1; break;
    case MM_KEY_HOME: m->cursor = 0; break;
    case MM_KEY_END:  m->cursor = n - 1; break;
    default: break;
    }
    clamp_scroll(m);
}

static bool is_move(int key)
{
    return key == MM_KEY_UP || key == MM_KEY_DOWN || key == MM_KEY_PGUP || key == MM_KEY_PGDN ||
           key == MM_KEY_HOME || key == MM_KEY_END;
}

/* Entrée de la page principale d'où vient le sélecteur. */
static int back_cursor(const mt_menu *m)
{
    if (m->target >= 0) return m->target;
    item it[IT_MAX];
    int n = main_items(m, it);
    for (int i = 0; i < n; i++)
        if ((m->target == MM_TARGET_TAPE && it[i].kind == IT_TAPE_PLAY) ||
            (m->target == MM_TARGET_GAMES && it[i].kind == IT_GAME_FILES))
            return i;
    return 0;
}

static void go_main(mt_menu *m, int cursor)
{
    m->page = MM_PAGE_MAIN;
    m->cursor = cursor;
    m->scroll = 0;
}

mm_action mm_key(mt_menu *m, int key)
{
    mm_action a = { MM_ACT_NONE, 0, 0, 0 };
    if (m->page == MM_PAGE_NET) {
        int k = osd_key_from_hid(key);
        if (k < 0) return a;
        switch (osd_netcfg_key(&m->nc, k)) {
        case OSD_NETCFG_SAVE: a.type = MM_ACT_NET_SAVE; /* fallthrough */
        case OSD_NETCFG_CANCEL: {
            item it[IT_MAX];
            int n = main_items(m, it), cur = 0;
            for (int i = 0; i < n; i++) if (it[i].kind == IT_NET) cur = i;
            go_main(m, cur);
            break;
        }
        default: break;
        }
        return a;
    }
    if (is_move(key)) { move(m, key); return a; }

    if (m->page == MM_PAGE_BROWSE) {
        if (key == MM_KEY_ESC || key == MM_KEY_LEFT || key == MM_KEY_BS) {
            go_main(m, back_cursor(m));
            return a;
        }
        if (key == MM_KEY_ENTER) {
            int back = back_cursor(m);
            if (m->target == MM_TARGET_GAMES) {
                if (m->cursor > 0) { a.type = MM_ACT_GAME_FILE; a.file = m->cursor - 1; }
            } else if (m->target == MM_TARGET_TAPE) {
                if (m->cursor == 0) a.type = MM_ACT_TAPE_EJECT;
                else { a.type = MM_ACT_TAPE_INSERT; a.file = m->cursor - 1; }
            } else {
                a.unit = m->target;
                if (m->cursor == 0) a.type = MM_ACT_EJECT;
                else { a.type = MM_ACT_INSERT; a.file = m->cursor - 1; }
            }
            go_main(m, back);
            return a;
        }
        if (key > ' ' && key < 0x7F) {                        /* saut au fichier suivant de cette initiale */
            for (int k = 1; k <= m->nfiles; k++) {
                int i = (m->cursor - 1 + k + m->nfiles) % m->nfiles;
                if (lower(short_name(m->files[i].name)[0]) == lower((char)key)) { m->cursor = i + 1; break; }
            }
            clamp_scroll(m);
        }
        return a;
    }

    if (m->page == MM_PAGE_GAMES) {
        if (key == MM_KEY_ESC || key == MM_KEY_LEFT || key == MM_KEY_BS) {
            item it[IT_MAX];
            int n = main_items(m, it), c = 0;
            for (int i = 0; i < n; i++) if (it[i].kind == IT_GAMES) c = i;
            go_main(m, c);
            return a;
        }
        if (key == MM_KEY_ENTER && m->ngames) { a.type = MM_ACT_GAME; a.game = m->cursor; }
        int i = (key & 0x5F) - 'A';                        /* lettre du jeu, comme l'ancien menu */
        if (key >= 'A' && key <= 'z' && i >= 0 && i < m->ngames) { a.type = MM_ACT_GAME; a.game = i; m->cursor = i; }
        return a;
    }

    item it[IT_MAX];
    int n = main_items(m, it);
    if (m->cursor >= n) m->cursor = 0;
    item cur = it[m->cursor];
    if (key == MM_KEY_ESC) { a.type = MM_ACT_RESUME; return a; }
    if (key >= '0' && key <= '7' && m->disks) { m->cursor = key - '0'; return a; }
    if (cur.kind == IT_UNIT) {
        a.unit = cur.unit;
        if (key == MM_KEY_ENTER || key == MM_KEY_RIGHT) {
            mm_scan(m);
            m->target = cur.unit;
            m->page = MM_PAGE_BROWSE;
            m->cursor = 0;                                     /* sur l'image en place, sinon « éjecter » */
            const char *path = m->disks->unit[cur.unit].path;
            for (int i = 0; i < m->nfiles; i++)
                if (path[0] && !strcmp(m->files[i].name, path)) m->cursor = i + 1;
            m->scroll = 0;
            clamp_scroll(m);
            if (!m->usb && !m->net) mm_message(m, true, "Ni clé USB ni réseau : aucune image à proposer");
        } else if (key == MM_KEY_DEL || key == MM_KEY_BS) a.type = MM_ACT_EJECT;
        else if (key == 'l' || key == 'L') a.type = MM_ACT_RO;
        else if (key == 'g' || key == 'G') a.type = MM_ACT_GEOMETRY;
        return a;
    }
    if (cur.kind == IT_TAPE_PLAY && (key == MM_KEY_DEL || key == MM_KEY_BS)) { a.type = MM_ACT_TAPE_EJECT; return a; }
    if (key != MM_KEY_ENTER && key != MM_KEY_RIGHT) return a;
    switch (cur.kind) {
    case IT_TAPE_PLAY:
        mm_scan_kind(m, MM_SCAN_WAV);
        m->target = MM_TARGET_TAPE;
        m->page = MM_PAGE_BROWSE;
        m->cursor = 0;
        for (int i = 0; i < m->nfiles; i++)
            if (m->tape_name && m->tape_name[0] && !strcmp(m->files[i].name, m->tape_name)) m->cursor = i + 1;
        m->scroll = 0;
        clamp_scroll(m);
        if (!m->usb && !m->net) mm_message(m, true, "Ni clé USB ni réseau : aucune bande à proposer");
        break;
    case IT_TAPE_REC: a.type = MM_ACT_TAPE_RECORD; break;
    case IT_TAPE_SPEED: a.type = MM_ACT_TAPE_SPEED; break;
    case IT_KEYBOARD: a.type = MM_ACT_KEYBOARD; break;
    case IT_GAME_FILES:
        mm_scan_kind(m, MM_SCAN_GAME);
        m->target = MM_TARGET_GAMES;
        m->page = MM_PAGE_BROWSE;
        m->cursor = m->nfiles ? 1 : 0;
        m->scroll = 0;
        if (!m->usb && !m->net) mm_message(m, true, "Ni clé USB ni réseau : aucun jeu à proposer");
        break;
    case IT_NET:
        osd_netcfg_load(&m->nc, m->cfg);
        m->page = MM_PAGE_NET;
        break;
    case IT_GAMES:  m->page = MM_PAGE_GAMES; m->cursor = 0; m->scroll = 0; break;
    case IT_RESCAN: a.type = MM_ACT_RESCAN; break;
    case IT_RESET:  a.type = MM_ACT_RESET; break;
    default:        a.type = MM_ACT_RESUME; break;
    }
    return a;
}

/* ---- Dessin : brique commune du socle osd_panel.h (panneau de contrôle de l'Oric de reload : bandeau,
 * panneaux titrés, barre de sélection, boutons, pied d'aide, sélecteur superposé) ; la mise en page est
 * propre au Microtan : grille de 120 x 34 cellules (960 x 544). ---- */

/* Géométrie du panneau de l'Oric (oric_menu.h) : zone de 100 x 30 cellules centrée dans la grille,
 * colonnes de 47 cellules en C + 2 et C + 51. */
#define R0  ((OSD_ROWS - 30) / 2)
#define C0  ((OSD_COLS - 100) / 2)
#define LC  (C0 + 2)
#define LW  47
#define RC  (C0 + 51)
#define RW  47
#define POP_TOP   (R0 + 5)          /* sélecteur superposé (comme l'Oric : C + 12, 76 de large) */
#define POP_LEFT  (C0 + 12)
#define POP_W     76

static int find_item(const item *it, int n, int kind, int unit)
{
    for (int i = 0; i < n; i++) if (it[i].kind == kind && (kind != IT_UNIT || it[i].unit == unit)) return i;
    return -1;
}

static void draw_units(const mt_menu *m, osd_surface_t *s, const item *it, int n, bool main_page)
{
    char buf[96];
    if (!m->disks) {
        osd_panel_box(s, R0 + 5, LC, 4, LW, OSD_FLOP_L, "Disquettes");
        osd_puts(s, R0 + 6, LC + 3, "TANDOS : variante Colour VDU", OSD_PANEL_DIM, -1);
        osd_puts(s, R0 + 7, LC + 3, "(TANBUG V3B, make firmware-vdu)", OSD_PANEL_DIM, -1);
        return;
    }
    osd_panel_box(s, R0 + 5, LC, 11, LW, OSD_FLOP_L, "Disquettes TANDOS");
    for (int u = 0; u < TD_UNITS; u++) {
        int row = R0 + 6 + u;
        bool sel = main_page && m->cursor == find_item(it, n, IT_UNIT, u);
        const dk_unit *du = &m->disks->unit[u];
        osd_panel_item_bar(s, row, LC + 1, LW - 2, sel);
        snprintf(buf, sizeof buf, "%d:", u);
        osd_puts(s, row, LC + 3, buf, osd_panel_acc(sel), -1);
        if (!du->path[0]) { osd_puts(s, row, LC + 7, "— vide —", osd_panel_dim(sel), -1); continue; }
        osd_puts(s, row, LC + 7, dk_name(m->disks, u), osd_panel_base(sel), 24);
        bool ro = du->ro || du->forced_ro;
        if (du->pending) {
            osd_puts(s, row, LC + 33, "en attente", osd_panel_acc(sel), -1);
        } else if (dk_failed(m->disks, u)) {
            osd_putc(s, row, LC + 33, OSD_CROSS, osd_panel_err(sel));
            osd_puts(s, row, LC + 35, "erreur", osd_panel_dim(sel), -1);
        } else {
            osd_putc(s, row, LC + 33, ro ? OSD_LOCK : OSD_DOT, ro ? osd_panel_err(sel) : osd_panel_ok(sel));
            osd_puts(s, row, LC + 35, ro ? "protégée" : "écriture", osd_panel_dim(sel), -1);
        }
    }
    osd_puts(s, R0 + 14, LC + 3, "unité = lecteur × 2 + face ; L, G : options", OSD_PANEL_DIM, LW - 4);
}

static void draw_main(const mt_menu *m, osd_surface_t *s, bool main_page)
{
    item it[IT_MAX];
    int n = main_items(m, it);
    char buf[96];
    draw_units(m, s, it, n, main_page);

    /* Jeux */
    int jr = R0 + 17;
    osd_panel_box(s, jr, LC, 4, LW, OSD_CART_L, "Jeux");
    int gi = find_item(it, n, IT_GAMES, 0), fi = find_item(it, n, IT_GAME_FILES, 0);
    {
        bool sel = main_page && gi >= 0 && m->cursor == gi;
        osd_panel_item_bar(s, jr + 1, LC + 1, LW - 2, sel);
        if (gi >= 0) {
            osd_puts(s, jr + 1, LC + 3, "Jeux intégrés", osd_panel_base(sel), -1);
            snprintf(buf, sizeof buf, "(%d)", m->ngames);
            osd_puts(s, jr + 1, LC + 17, buf, osd_panel_dim(sel), -1);
        } else osd_puts(s, jr + 1, LC + 3, "aucun jeu intégré", OSD_PANEL_DIM, -1);
        sel = main_page && m->cursor == fi;
        osd_panel_item_bar(s, jr + 2, LC + 1, LW - 2, sel);
        osd_puts(s, jr + 2, LC + 3, "Jeux de la clé et du réseau", osd_panel_base(sel), -1);
        osd_puts(s, jr + 2, LC + 31, ".m65 .dmp", osd_panel_dim(sel), -1);
    }

    /* Cassette */
    if (m->tape) {
        osd_panel_box(s, R0 + 5, RC, 6, RW, OSD_TAPE_L, "Cassette");
        for (int k = 0; k < 2; k++) {
            int idx = find_item(it, n, k ? IT_TAPE_REC : IT_TAPE_PLAY, 0), row = R0 + 6 + k;
            bool sel = main_page && m->cursor == idx;
            osd_panel_item_bar(s, row, RC + 1, RW - 2, sel);
            osd_putc(s, row, RC + 3, k ? OSD_DOT : OSD_TRI_R, osd_panel_acc(sel));
            const char *name = k ? m->rec_name : m->tape_name;
            if (!name || !name[0]) {
                osd_puts(s, row, RC + 5, k ? "— enregistrer : Entrée —" : "— pas de bande —", osd_panel_dim(sel), -1);
                continue;
            }
            osd_puts(s, row, RC + 5, short_name(name), osd_panel_base(sel), 22);
            if (k) osd_puts(s, row, RC + 30, "enregistre", osd_panel_err(sel), -1);
            else {
                snprintf(buf, sizeof buf, "%s %u:%02u", m->tape_playing ? "défile" : "fin", (unsigned)(m->tape_seconds / 60),
                         (unsigned)(m->tape_seconds % 60));
                osd_puts(s, row, RC + 30, buf, osd_panel_dim(sel), -1);
            }
        }
        bool sel = main_page && m->cursor == find_item(it, n, IT_TAPE_SPEED, 0);
        osd_panel_item_bar(s, R0 + 8, RC + 1, RW - 2, sel);
        osd_puts(s, R0 + 8, RC + 3, "Lecture :", osd_panel_base(sel), -1);
        osd_puts(s, R0 + 8, RC + 13, m->tape_half ? "demi-vitesse (K7 d'époque)" : "vitesse normale", osd_panel_acc(sel), -1);
        osd_puts(s, R0 + 9, RC + 3, "XBUG D, F ; .wav défile, .tap/.hex en RAM", OSD_PANEL_DIM, RW - 4);
    } else {
        osd_panel_box(s, R0 + 5, RC, 3, RW, OSD_TAPE_L, "Cassette");
        osd_puts(s, R0 + 6, RC + 3, "sans TANEX : pas de cassette", OSD_PANEL_DIM, -1);
    }

    /* Clé USB et réseau */
    osd_panel_box(s, R0 + 11, RC, 5, RW, OSD_USB_L, "Clé USB et réseau");
    osd_puts(s, R0 + 12, RC + 3, m->usb ? "Clé montée" : "Aucune clé", OSD_PANEL, -1);
    osd_putc(s, R0 + 13, RC + 3, m->net ? OSD_CHECK : OSD_CROSS, m->net ? OSD_PANEL_OK : OSD_PANEL_DIM);
    if (m->net) snprintf(buf, sizeof buf, "réseau : net: sur %s", m->net_label ? m->net_label : "TNFS");
    else if (m->net_label && *m->net_label) snprintf(buf, sizeof buf, "réseau : absent (%s)", m->net_label);
    else snprintf(buf, sizeof buf, "réseau : absent");
    osd_puts(s, R0 + 13, RC + 5, buf, OSD_PANEL_DIM, RW - 6);
    {
        bool sel = main_page && m->cursor == find_item(it, n, IT_NET, 0);
        osd_panel_item_bar(s, R0 + 14, RC + 1, RW - 2, sel);
        osd_putc(s, R0 + 14, RC + 3, OSD_TRI_R, osd_panel_acc(sel));
        osd_puts(s, R0 + 14, RC + 5, "Réseau : serveur TNFS, Wi-Fi", osd_panel_base(sel), -1);
    }

    /* Clavier */
    int ki = find_item(it, n, IT_KEYBOARD, 0);
    if (ki >= 0) {
        osd_panel_box(s, R0 + 17, RC, 3, RW, 0, "Clavier");
        bool sel = main_page && m->cursor == ki;
        osd_panel_item_bar(s, R0 + 18, RC + 1, RW - 2, sel);
        osd_puts(s, R0 + 18, RC + 3, "Clavier :", osd_panel_base(sel), -1);
        osd_puts(s, R0 + 18, RC + 13, m->azerty ? "AZERTY (français)" : "QWERTY (US)", osd_panel_acc(sel), -1);
    }

    /* Actions (positions de l'Oric) */
    static const char *const labels[3] = { "Relire la clé et le réseau", "Réinitialiser (F12)", "Reprendre" };
    static const int kinds[3] = { IT_RESCAN, IT_RESET, IT_RESUME }, cols[3] = { 2, 34, 70 }, widths[3] = { 30, 34, 28 };
    for (int i = 0; i < 3; i++)
        osd_panel_button(s, R0 + 24, C0 + cols[i], widths[i], labels[i], main_page && m->cursor == find_item(it, n, kinds[i], 0));
}

static void draw_browse(const mt_menu *m, osd_surface_t *s)
{
    char buf[128];
    uint8_t icon = m->target == MM_TARGET_TAPE ? OSD_TAPE_L : m->target == MM_TARGET_GAMES ? OSD_CART_L : OSD_FLOP_L;
    if (m->target == MM_TARGET_TAPE) snprintf(buf, sizeof buf, "Cassette — choisir une bande .wav, ou un .tap/.hex (chargé en RAM)");
    else if (m->target == MM_TARGET_GAMES) snprintf(buf, sizeof buf, "Jeux — choisir un instantané (.m65, .dmp) : le Microtan redémarre dessus");
    else snprintf(buf, sizeof buf, "Unité %d: (lecteur %d face %d) — choisir une image", m->target, m->target >> 1, m->target & 1);
    osd_panel_popup(s, POP_TOP, POP_LEFT, MM_VISIBLE + 4, POP_W, icon, buf);
    int n = m->nfiles + 1;
    for (int k = 0; k < MM_VISIBLE && m->scroll + k < n; k++) {
        int i = m->scroll + k, row = POP_TOP + 2 + k;
        uint8_t base, dim;
        osd_panel_popup_row(s, row, POP_LEFT, POP_W, i == m->cursor, &base, &dim);
        if (i == 0) {
            osd_puts(s, row, POP_LEFT + 4, m->target == MM_TARGET_TAPE ? "(aucune : retirer la bande)"
                                     : m->target == MM_TARGET_GAMES ? "(retour)" : "(aucune : éjecter)", dim, -1);
            continue;
        }
        const mm_file *f = &m->files[i - 1];
        bool net = !strncmp(f->name, NEO_NET_PREFIX, sizeof NEO_NET_PREFIX - 1);
        osd_putc(s, row, POP_LEFT + 4, net ? OSD_DOT : OSD_USB_L, dim);
        if (!net) osd_putc(s, row, POP_LEFT + 5, OSD_USB_R, dim);
        osd_puts(s, row, POP_LEFT + 7, short_name(f->name), base, 56);
        osd_panel_size(buf, sizeof buf, f->size);
        osd_puts(s, row, POP_LEFT + 66, buf, dim, -1);
        osd_puts(s, row, POP_LEFT + 77, net ? "réseau" : "clé USB", dim, -1);
    }
    if (m->nfiles == 0)
        osd_puts(s, POP_TOP + 4, POP_LEFT + 4, m->usb || m->net ? "Aucun fichier de ce type à la racine" : "Ni clé USB ni réseau",
                 OSD_PANEL_POPUP_ERR, -1);
    osd_panel_scrollbar(s, POP_TOP + 2, POP_LEFT + POP_W - 2, MM_VISIBLE, m->scroll, n);
    if (n > MM_VISIBLE) {
        snprintf(buf, sizeof buf, " %d-%d / %d ", m->scroll + 1, m->scroll + MM_VISIBLE < n ? m->scroll + MM_VISIBLE : n, n);
        osd_puts(s, POP_TOP + MM_VISIBLE + 3, POP_LEFT + POP_W - 4 - osd_strlen(buf), buf, OSD_PANEL_POPUP_ACC, -1);
    }
}

static void draw_games(const mt_menu *m, osd_surface_t *s)
{
    osd_panel_popup(s, POP_TOP, POP_LEFT, MM_VISIBLE + 4, POP_W, OSD_CART_L, "Jeux intégrés (le Microtan redémarre sur le jeu)");
    for (int k = 0; k < MM_VISIBLE && m->scroll + k < m->ngames; k++) {
        int i = m->scroll + k, row = POP_TOP + 2 + k;
        uint8_t base, dim;
        char buf[8];
        osd_panel_popup_row(s, row, POP_LEFT, POP_W, i == m->cursor, &base, &dim);
        snprintf(buf, sizeof buf, "%c", 'A' + i);
        osd_puts(s, row, POP_LEFT + 4, buf, i == m->cursor ? dim : OSD_PANEL_POPUP_ACC, -1);
        osd_puts(s, row, POP_LEFT + 7, m->games[i], base, -1);
    }
    osd_panel_scrollbar(s, POP_TOP + 2, POP_LEFT + POP_W - 2, MM_VISIBLE, m->scroll, m->ngames);
}

void mm_draw(const mt_menu *m, osd_surface_t *s)
{
    osd_clear(s, OSD_PANEL_BG);
    osd_panel_header(s, R0, C0 + 3, m->title ? m->title : "MICROTAN 65", C0 + 30, "panneau de contrôle",
                     C0 + 97, "Neo6502");
    bool main_page = m->page == MM_PAGE_MAIN;
    draw_main(m, s, main_page);
    if (m->message[0]) osd_panel_message(s, R0 + 26, C0 + 3, m->error, m->message, 93);

    static const char *const help_main[4][2] = { { " Flèches ", "choisir" }, { " Entrée ", "ouvrir, valider" },
                                                 { " Suppr ", "éjecter" }, { " Échap ", "reprendre" } };
    static const char *const help_list[4][2] = { { " Flèches ", "choisir" }, { " Entrée ", "valider" },
                                                 { " Lettre ", "aller à" }, { " Échap ", "retour" } };
    osd_panel_footer(s, R0 + 28, C0 + 2, main_page ? help_main : help_list, 4, C0 + 86, "F1 : ce menu");

    if (m->page == MM_PAGE_BROWSE) draw_browse(m, s);
    else if (m->page == MM_PAGE_GAMES) draw_games(m, s);
    else if (m->page == MM_PAGE_NET) osd_netcfg_draw(s, &m->nc, POP_TOP, C0 + 18);
}

void mm_surface_text(const osd_surface_t *s, char *out)
{
    for (int r = 0; r < OSD_ROWS; r++) {
        for (int c = 0; c < OSD_COLS; c++) {
            uint8_t ch = s->ch[r][c];
            *out++ = ch >= 0x20 && ch < 0x7F ? (char)ch : ch >= 0xC0 ? 'e' : ch == OSD_HLINE ? '-' :
                     ch == OSD_VLINE ? '|' : ch == 0xA0 || ch < 0x20 ? ' ' : '*';
        }
        *out++ = '\n';
    }
    *out = 0;
}
