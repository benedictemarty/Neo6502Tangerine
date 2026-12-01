/* SPDX-License-Identifier: EUPL-1.2 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pico/stdlib.h"
#include "hardware/sync.h"

#define NEO_STORAGE_IMPL
#include "devices/neo_storage.h"
#include "neo_net.h"   /* montage du volume réseau (socle) : porte les implémentations de TNFS, du modem AT et du relais série */

#include "ui.h"
#include "wavfile.h"
#include "hid_keys.h"
#include "snapshot.h"
#include "tapfile.h"
#include "hexfile.h"

/* Socle : clé USB (msc_app.c, neo_storage_fatfs.c) et modem (neo_cdc_serial.c) */
extern bool msc_inquiry_complete;
extern void msc_poll(void);
extern const neo_storage_ops_t neo_storage_fatfs_ops;

volatile bool osd_visible;
osd_surface_t osd_surfaces[2];
volatile int osd_front;
extern volatile uint32_t diag_frames;           /* images du cœur 1 (main.c) */

static mt_menu menu;
static dk_set disks;
static mt_machine *machine;
static bool usb_mounted;
static bool dirty = true;                       /* surface à redessiner */

/* Touches du menu : posées par les rappels USB, traitées par ui_poll. Noms distincts de la file du Microtan
 * (key_head, key_tail de main.c) : tools/carte.py trouve les variables par leur nom dans l'ELF. */
static volatile uint16_t menu_keys[16];
static volatile uint32_t menu_key_head, menu_key_tail;

static void push_key(int k)
{
    if (menu_key_tail - menu_key_head < 16) { menu_keys[menu_key_tail % 16] = (uint16_t)k; menu_key_tail++; }
}

void ui_toggle(void)
{
    if (!osd_visible) { mm_open(&menu); dirty = true; }
    osd_visible = !osd_visible;
}

bool ui_hid_key(uint8_t k)
{
    if (!osd_visible) return false;
    switch (k) {
    case 0x52: case 0x51: case 0x50: case 0x4F: case 0x4B: case 0x4E: case 0x4A: case 0x4D:
        push_key(0x100 | k); return true;                       /* flèches, pages, début, fin */
    case 0x2B: push_key(0x100 | k); return true;                /* Tab (page Réseau) */
    case 0x28: case 0x58: push_key(MM_KEY_ENTER); return true;
    case 0x29: push_key(MM_KEY_ESC); return true;
    case 0x2A: push_key(MM_KEY_BS); return true;
    case 0x4C: push_key(MM_KEY_DEL); return true;
    default: return false;                                      /* lettres : par ui_ascii_key */
    }
}

bool ui_ascii_key(int code)
{
    if (!osd_visible) return false;
    if (code >= ' ' && code < 0x7F) push_key(code);        /* espace compris (nom de réseau, mot de passe) */
    return true;
}

static void tape_speed(bool half);    /* cassette, plus bas */

/* ---- MICROTAN.CFG (clé USB) ---- */

static char cfg_text[DK_CONFIG_MAX];
static dk_cfg_status cfg_status = DK_CFG_ABSENT;

static void config_load(void)
{
    cfg_status = dk_config_load(cfg_text);
    dk_config_parse(&disks, cfg_text);
    hk_set_layout(disks.azerty ? HK_AZERTY : HK_QWERTY);
    menu.azerty = disks.azerty;
    tape_speed(disks.tape_half);
    if (disks.card) dk_config_apply(&disks);
    menu.net_label = disks.net;
    menu.cfg = cfg_text;
}

static void config_save(void)
{
    static char out[1200];
    if (!usb_mounted) return;
    if (dk_config_problem(cfg_status)) { mm_message(&menu, true, dk_config_problem(cfg_status)); return; }
    int n = dk_config_format(&disks, cfg_text, out, sizeof out);
    if (n < 0 || (size_t)n >= sizeof cfg_text) { mm_message(&menu, true, "MICROTAN.CFG trop long : non enregistré"); return; }
    if (!dk_config_write(cfg_status, out, n)) {
        mm_message(&menu, true, "MICROTAN.CFG : écriture impossible");
        return;
    }
    memcpy(cfg_text, out, (size_t)n);
    cfg_text[n] = 0;
}

/* ---- Clé USB ---- */

static void usb_poll(void)
{
    msc_poll();
    if (msc_inquiry_complete && !usb_mounted) {
        usb_mounted = true;
        neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_fatfs_ops, "");
        config_load();
        printf("Clé USB montée\n");
        const char *problem = dk_config_problem(cfg_status);
        mm_message(&menu, problem != NULL, problem ? problem : "Clé USB montée");
        dirty = true;
    } else if (!msc_inquiry_complete && usb_mounted) {
        usb_mounted = false;
        if (disks.card) dk_suspend_volume(&disks, NEO_VOL_USB);
        neo_storage_set(NEO_VOL_USB, "Clé USB", NULL, NULL);
        mm_message(&menu, true, "Clé USB retirée");
        dirty = true;
    }
    menu.usb = usb_mounted;
}

/* ---- Réseau net: (TNFS par le modem Wi-Fi Neo6502picowifi) : montage par neo_net.c du socle ---- */

static neo_net_t net;
static bool net_inited;

/* Réactions de la machine aux événements du montage */
static void net_event(neo_net_event_t ev, void *user)
{
    (void)user;
    switch (ev) {
    case NEO_NET_CONNECTING:
        break;
    case NEO_NET_TNFS_PORT_ENABLED:
        mm_message(&menu, false, "Réseau : port TNFS du modem activé, redémarrage du modem");
        dirty = true;
        break;
    case NEO_NET_MOUNTED:
        if (disks.card) dk_retry_pending(&disks);
        menu.net = true;
        mm_message(&menu, false, "Réseau monté");
        dirty = true;
        break;
    case NEO_NET_FAILED:
        menu.net = false;
        mm_message(&menu, true, "Réseau : serveur injoignable");
        dirty = true;
        break;
    case NEO_NET_REMOVED:   /* modem retiré : le volume n'existe plus */
        if (disks.card) dk_suspend_volume(&disks, NEO_VOL_NET);
        neo_storage_set(NEO_VOL_NET, "Réseau", NULL, NULL);
        menu.net = false;
        mm_message(&menu, true, "Réseau : modem retiré");
        dirty = true;
        break;
    }
}

/* Copie bornée (les champs de neo_net_t sont plus courts que ceux de TANDOS.CFG : coupés, jamais débordés) */
static void net_copy(char *dst, size_t n, const char *src)
{
    size_t i = 0;
    while (i + 1 < n && src[i]) { dst[i] = src[i]; i++; }
    dst[i] = 0;
}

static void net_poll(void)
{
    if (!net_inited) {
        neo_net_init(&net, net_event, 0);
        net_inited = true;
    }
    /* Réglages de TANDOS.CFG / du menu, relus à chaque image (copie bornée) */
    net_copy(net.server, sizeof net.server, disks.net);
    net_copy(net.ssid, sizeof net.ssid, disks.wifi);
    net_copy(net.password, sizeof net.password, disks.wifi_pass);
    neo_net_poll(&net);
    menu.net = neo_net_mounted(&net);
}

/* Page Réseau validée : réglages pris dans menu.nc, MICROTAN.CFG réécrit (autres lignes gardées), montage relancé.
 * Sans clé, les réglages valent pour la session seulement. */
static void net_save(void)
{
    static char out[1200];
    int n = osd_netcfg_merge(&menu.nc, cfg_text, out, sizeof out);
    bool fits = n >= 0 && (size_t)n < sizeof cfg_text;
    const char *problem = dk_config_problem(cfg_status);        /* fichier à ne pas réécrire */
    if (!fits && !problem) { mm_message(&menu, true, "MICROTAN.CFG trop long : réseau non enregistré"); return; }
    net_copy(disks.net, sizeof disks.net, menu.nc.server);
    net_copy(disks.wifi, sizeof disks.wifi, menu.nc.ssid);
    net_copy(disks.wifi_pass, sizeof disks.wifi_pass, menu.nc.pass);
    if (fits) {
        memcpy(cfg_text, out, (size_t)n);
        cfg_text[n] = 0;
    }
    if (!usb_mounted) mm_message(&menu, false, "Réseau pris en compte (aucune clé : non enregistré)");
    else if (problem) mm_message(&menu, true, problem);
    else if (!dk_config_write(cfg_status, out, n)) mm_message(&menu, true, "MICROTAN.CFG : écriture impossible");
    else mm_message(&menu, false, "Réseau enregistré");
    if (net_inited) neo_net_retry(&net);
}

/* Recherche des réseaux Wi-Fi : sans blocage (neo_net_scan_start, puis neo_net_scan_poll à chaque image) */
static void net_scan_service(void)
{
    static bool started;
    osd_netcfg_t *c = &menu.nc;
    if (!osd_netcfg_scan_pending(c)) { started = false; return; }     /* pas demandée, ou annulée par Échap */
    if (!started) {
        if (net_inited && neo_net_scan_start(&net, c->ap, NEO_WIFI_AP_MAX)) started = true;
        else { osd_netcfg_scan_failed(c); dirty = true; }
        return;
    }
    int n = neo_net_scan_poll(&net);
    if (n == NEO_NET_SCAN_PENDING) return;
    started = false;
    if (n < 0) osd_netcfg_scan_failed(c);
    else osd_netcfg_set_aps(c, c->ap, n);
    dirty = true;
}

/* ---- Cassette (TANEX) : bandes .wav lues en flux sur la clé ou le réseau, enregistrements sur la clé ---- */

#define REC_RATE 22050u
static mt_tape tape;
static neo_file_t tape_file, rec_file;
static wv_reader tape_wav;
static wv_writer rec_wav;
static char tape_path[DK_PATH_MAX], rec_path[16];

static void tape_eject(void)
{
    tape.read = NULL;
    tape.playing = false;
    neo_file_close(&tape_file);
    tape_path[0] = 0;
}

static bool tape_insert(const char *path)
{
    tape_eject();
    if (!neo_file_open_path(&tape_file, path, NEO_READ)) return false;
    if (!wv_open(&tape_wav, neo_file_read_cb, &tape_file, tape_file.size)) { neo_file_close(&tape_file); return false; }
    tp_insert(&tape, wv_sample, &tape_wav, tape_wav.rate);
    tp_play(&tape);                                     /* comme MAME : la bande défile aussitôt */
    snprintf(tape_path, sizeof tape_path, "%s", path);
    return true;
}

/* Vitesse de lecture de la cassette (menu F1, MICROTAN.CFG) */
static void tape_speed(bool half)
{
    tp_set_half(&tape, half);
    menu.tape_half = half;
}

static void record_toggle(void)
{
    if (rec_path[0]) {                                  /* arrêt */
        tape.write = NULL;
        bool ok = wv_close(&rec_wav) & neo_file_close(&rec_file);
        char msg[64];
        snprintf(msg, sizeof msg, ok ? "%s enregistré" : "%s : écriture incomplète", rec_path);
        mm_message(&menu, !ok, msg);
        rec_path[0] = 0;
        return;
    }
    if (!usb_mounted) { mm_message(&menu, true, "Enregistrement : pas de clé USB"); return; }
    for (int n = 1; n < 1000; n++) {                    /* premier nom libre K7_001.WAV… */
        char name[16];
        neo_file_t probe;
        snprintf(name, sizeof name, "K7_%03d.WAV", n);
        if (neo_file_open(&probe, NEO_VOL_USB, name, NEO_READ)) { neo_file_close(&probe); continue; }
        if (!neo_file_open(&rec_file, NEO_VOL_USB, name, NEO_WRITE | NEO_CREATE) ||
            !wv_create(&rec_wav, neo_file_write_cb, &rec_file, REC_RATE)) {
            neo_file_close(&rec_file);
            break;
        }
        snprintf(rec_path, sizeof rec_path, "%s", name);
        tp_record(&tape, wv_put, &rec_wav, REC_RATE);
        return;
    }
    mm_message(&menu, true, "Enregistrement : fichier impossible à créer");
}

/* ---- Jeux de la clé et du réseau (.m65, .dmp) ---- */

static void game_file(const char *path)
{
    neo_file_t f;
    char msg[96];
    uint8_t head[4];
    if (!neo_file_open_path(&f, path, NEO_READ) || !neo_file_read(&f, 0, head, f.size < 4 ? f.size : 4)) {
        neo_file_close(&f);
        mm_message(&menu, true, "Jeu illisible");
        return;
    }
    size_t need = f.size == MT_DMP_SIZE ? 0x2000 : mt_m65_ram_bytes(head, f.size);
    uint32_t have = machine->tanram && machine->ram_size >= 0x2000 ? MT_RAM_MAX : machine->ram_size;
    if (!need) {
        snprintf(msg, sizeof msg, "%s : ni .DMP ni .M65 reconnu", path);
        mm_message(&menu, true, msg);
    } else if (need > have) {
        snprintf(msg, sizeof msg, "%s demande %u octets de RAM (%u présents ; TANRAM : option MT_TANRAM)",
                 path, (unsigned)need, (unsigned)have);
        mm_message(&menu, true, msg);
    } else if (ui_start_snapshot(neo_file_read_cb, &f, f.size, path)) {
        osd_visible = false;
    } else mm_message(&menu, true, "Jeu illisible (lecture interrompue)");
    neo_file_close(&f);
}

/* ---- Actions du menu ---- */

static void reinsert(int unit, bool ro, int spt)
{
    char path[DK_PATH_MAX];
    snprintf(path, sizeof path, "%s", disks.unit[unit].path);
    if (!path[0]) return;
    if (!dk_insert(&disks, unit, path, ro, spt)) mm_message(&menu, true, "Image introuvable : unité vidée");
}

static void action(mm_action a)
{
    char msg[96];
    switch (a.type) {
    case MM_ACT_INSERT:
        if (dk_insert(&disks, a.unit, menu.files[a.file].name, disks.unit[a.unit].ro, disks.unit[a.unit].spt)) {
            snprintf(msg, sizeof msg, "Unité %d: %s insérée", a.unit, dk_name(&disks, a.unit));
            mm_message(&menu, false, msg);
        } else mm_message(&menu, true, "Image illisible ou de taille inconnue (35 à 80 pistes de 9 ou 10 secteurs)");
        config_save();
        break;
    case MM_ACT_EJECT:
        dk_eject(&disks, a.unit);
        snprintf(msg, sizeof msg, "Unité %d: vide", a.unit);
        mm_message(&menu, false, msg);
        config_save();
        break;
    case MM_ACT_RO:
        reinsert(a.unit, !disks.unit[a.unit].ro, disks.unit[a.unit].spt);
        config_save();
        break;
    case MM_ACT_GEOMETRY: {
        int s = disks.unit[a.unit].spt;
        reinsert(a.unit, disks.unit[a.unit].ro, s == 0 ? 9 : s == 9 ? 10 : 0);
        config_save();
        break;
    }
    case MM_ACT_RESCAN:
        if (disks.card) dk_retry_pending(&disks);
        snprintf(msg, sizeof msg, "%d image(s) trouvée(s)", mm_scan(&menu));
        mm_message(&menu, false, msg);
        break;
    case MM_ACT_TAPE_INSERT: {
        const char *name = menu.files[a.file].name;
        size_t len = strlen(name);
        if (len > 4 && (name[len - 3] | 0x20) == 't' && (name[len - 2] | 0x20) == 'a' && (name[len - 1] | 0x20) == 'p') {
            neo_file_t f;                               /* .TAP : chargé aussitôt en RAM, sans lancement */
            tap_info ti;
            bool ok = neo_file_open_path(&f, name, NEO_READ) && tap_load_stream(machine, neo_file_read_cb, &f, f.size, &ti);
            neo_file_close(&f);
            if (ok) snprintf(msg, sizeof msg, "« %s » chargé en %04X-%04X", ti.name, ti.start, ti.end);
            else snprintf(msg, sizeof msg, "%s : .TAP illisible ou incohérent", name);
            mm_message(&menu, !ok, msg);
            break;
        }
        if (len > 4 && (name[len - 3] | 0x20) == 'h' && (name[len - 2] | 0x20) == 'e' && (name[len - 1] | 0x20) == 'x') {
            neo_file_t f;                               /* .HEX : idem, listing annoté */
            hex_info hi;
            hex_status st = HEX_ERR_READ;
            if (neo_file_open_path(&f, name, NEO_READ)) st = hex_load_stream(machine, neo_file_read_cb, &f, f.size, &hi);
            neo_file_close(&f);
            if (st == HEX_OK) snprintf(msg, sizeof msg, "%s : %u octets en %04X-%04X", name, (unsigned)hi.bytes, hi.first, hi.last);
            else snprintf(msg, sizeof msg, "%s : %s", name, hex_status_text(st));
            mm_message(&menu, st != HEX_OK, msg);
            break;
        }
        if (tape_insert(name)) {
            snprintf(msg, sizeof msg, "Bande %s : lecture", menu.files[a.file].name);
            mm_message(&menu, false, msg);
        } else mm_message(&menu, true, "Bande illisible (WAV PCM 8 ou 16 bits attendu)");
        break;
    }
    case MM_ACT_TAPE_EJECT:
        tape_eject();
        mm_message(&menu, false, "Bande retirée");
        break;
    case MM_ACT_TAPE_RECORD:
        record_toggle();
        break;
    case MM_ACT_TAPE_SPEED:
        disks.tape_half = !disks.tape_half;
        tape_speed(disks.tape_half);
        mm_message(&menu, false, disks.tape_half ? "Cassette : lecture à demi-vitesse (bandes enregistrées à 1,5 MHz)"
                                                 : "Cassette : lecture à vitesse normale");
        config_save();
        break;
    case MM_ACT_KEYBOARD:
        disks.azerty = !disks.azerty;
        menu.azerty = disks.azerty;
        hk_set_layout(disks.azerty ? HK_AZERTY : HK_QWERTY);
        mm_message(&menu, false, disks.azerty ? "Clavier AZERTY (français)" : "Clavier QWERTY (US)");
        config_save();
        break;
    case MM_ACT_NET_SAVE: net_save(); break;
    case MM_ACT_GAME_FILE: game_file(menu.files[a.file].name); break;
    case MM_ACT_GAME:   osd_visible = false; ui_start_game(a.game); break;
    case MM_ACT_RESET:  osd_visible = false; ui_reset(); break;
    case MM_ACT_RESUME: osd_visible = false; break;
    default: break;
    }
}

/* ---- Dessin : surface cachée, échangée quand le cœur 1 a fini une image ---- */

static bool draw(void)
{
    static uint32_t frames_at_swap;
    if (!dirty || !osd_visible) return false;
    if (diag_frames == frames_at_swap) return false;  /* le cœur 1 lit peut-être encore la surface cachée */
    int back = osd_front ^ 1;
    mm_draw(&menu, &osd_surfaces[back]);
    __dmb();
    osd_front = back;
    frames_at_swap = diag_frames;
    dirty = false;
    return true;
}

void ui_init(mt_machine *mt, tandos *card, const char *const *games, int ngames)
{
    machine = mt;
    mm_init(&menu);
    tp_init(&tape);
    if (mt->tanex) {                                    /* la cassette passe par la VIA n° 1 de TANEX */
        mt_attach_tape(mt, &tape);
        menu.tape = true;
    }
    menu.keyboard = true;
    menu.tape_name = tape_path;
    menu.rec_name = rec_path;
    dk_init(&disks, card);
    menu.disks = card ? &disks : NULL;
    for (int i = 0; i < ngames && i < MM_GAMES; i++) menu.games[menu.ngames++] = games[i];
    menu.net_label = disks.net;
    mm_draw(&menu, &osd_surfaces[0]);
}

/* Touche posée par la sonde (tools/carte.py menu, quitter) : UI_KEY_TOGGLE = F1, sinon code de touche du menu. */
#define UI_KEY_TOGGLE 0x1000
volatile int32_t diag_ui_key = -1;

void ui_poll(void)
{
    int32_t k = diag_ui_key;
    if (k >= 0) {
        diag_ui_key = -1;
        if (k == UI_KEY_TOGGLE) ui_toggle();
        else if (osd_visible) push_key(k);
    }
    usb_poll();
    net_poll();
    net_scan_service();
    while (menu_key_head != menu_key_tail) {
        int k = menu_keys[menu_key_head % 16];
        menu_key_head++;
        action(mm_key(&menu, k));
        dirty = true;
    }
    if (tape.read && tape.ended && !tape.playing) neo_file_close(&tape_file);   /* fin de bande : fichier libéré */
    menu.tape_playing = tape.playing;
    menu.tape_seconds = (uint32_t)(tape.play_cycles / TP_CLOCK_HZ);
    if (rec_path[0]) wv_service(&rec_wav);                      /* écriture sur la clé, hors du lot de cycles */
    if (usb_mounted == false && rec_path[0]) record_toggle();   /* clé retirée pendant un enregistrement */
    (void)machine;
    if (osd_visible) {                          /* état des unités (erreurs, attente) : rafraîchi régulièrement */
        static uint32_t last;
        if (diag_frames - last >= 30) { last = diag_frames; dirty = true; }
    }
    draw();
}
