/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * mt_host : Microtan 65 sur PC, headless.
 * Chaque accès bus est servi puis le temps avance d'un cycle (VIA, NMI) : une lecture d'un compteur de
 * VIA voit les cycles déjà écoulés, comme dans MAME.
 * CPU : cœur 65C02 de Phosphoneo (validé SingleStepTests), un accès bus par cycle.
 * Machine : cœur portable src/microtan.c.
 */
#define _POSIX_C_SOURCE 200809L   /* fileno, getaddrinfo, usleep (pilotes PC du socle) */
#define _DEFAULT_SOURCE
#include "cpu/cpu65c02.h"
#include "../src/microtan.h"
#include "../src/snapshot.h"
#include "../src/teletext.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Fichiers comme sur la carte : volumes neo_storage du socle (0 : dossier du PC à la place de la clé USB,
 * 1 : serveur TNFS, chemins « net:/… »). */
#define NEO_STORAGE_IMPL
#define NEO_TNFS_IMPL
#include "devices/neo_storage.h"
#include "devices/neo_tnfs.h"
#include "platforms/pc/neo_storage_posix.h"
#include "platforms/pc/neo_tnfs_udp.h"
#include "../src/disks.h"
#include "../src/wavfile.h"
#include "../src/tapfile.h"
#include "../src/hexfile.h"

#define KEY_INTERVAL 20000      /* cycles minimum entre deux touches (~27 ms à 750 kHz) */

typedef struct {
    mt_machine  mt;
    cpu65c02_t  cpu;
    bool        nmi;            /* NMI retardée arrivée à échéance */
    bool        free_fetch;     /* prochain accès sans avancer le temps (instantané, convention MAME) */
} host_t;

static host_t h;
static FILE *ay_log;              /* --ay-log */
static FILE *io_log;              /* --io-log : accès $BF00-$BFFF (comparaison avec tests/mame/io_log.lua) */

static uint8_t bus_read(void *ctx, uint16_t addr)
{
    host_t *hs = ctx;
    uint8_t v = mt_read(&hs->mt, addr);
    if (io_log && (addr & 0xFF00) == 0xBF00)
        fprintf(io_log, "%llu R %04X %02X\n", (unsigned long long)hs->cpu.cycles, addr, v);
    if (hs->free_fetch) hs->free_fetch = false;
    else if (mt_tick(&hs->mt, 1)) hs->nmi = true;
    return v;
}

static void bus_write(void *ctx, uint16_t addr, uint8_t value)
{
    host_t *hs = ctx;
    if (ay_log && addr >= 0xBC00 && addr <= 0xBC03)
        fprintf(ay_log, "%llu %04X %02X\n", (unsigned long long)hs->cpu.cycles, addr, value);
    if (io_log && (addr & 0xFF00) == 0xBF00)
        fprintf(io_log, "%llu W %04X %02X\n", (unsigned long long)hs->cpu.cycles, addr, value);
    mt_write(&hs->mt, addr, value);
    if (mt_tick(&hs->mt, 1)) hs->nmi = true;
}

static int load_file(const char *path, uint8_t *buf, size_t size)
{
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "mt_host: impossible d'ouvrir %s\n", path); return -1; }
    size_t n = fread(buf, 1, size, f);
    fclose(f);
    if (n != size) { fprintf(stderr, "mt_host: %s : %zu octets lus, %zu attendus\n", path, n, size); return -1; }
    return 0;
}

static int write_screen_text(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    for (int r = 0; r < MT_ROWS; r++) {
        for (int c = 0; c < MT_COLS; c++) {
            int i = r * MT_COLS + c;
            uint8_t v = h.mt.mem[MT_VRAM_BASE + i];
            fputc(h.mt.chunky_cell[i] ? '#' : (v >= 0x20 && v < 0x7F) ? v : '.', f);
        }
        fputc('\n', f);
    }
    return fclose(f);
}

static int write_pgm(const char *path)
{
    static uint8_t px[MT_SCREEN_W * MT_SCREEN_H];
    mt_render(&h.mt, px);
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    fprintf(f, "P5\n%d %d\n255\n", MT_SCREEN_W, MT_SCREEN_H);
    for (int i = 0; i < MT_SCREEN_W * MT_SCREEN_H; i++)
        fputc(px[i] ? 255 : 0, f);
    return fclose(f);
}

/* Instantané .dmp/.m65 : mémoire et E/S par le bus, puis registres du 6502 (comme MAME). */
static int load_snapshot(const char *path, bool boot)
{
    static uint8_t stub[MT_BOOT_LEN];
    static uint8_t buf[66000];
    FILE *f = fopen(path, "rb");
    if (!f) { fprintf(stderr, "mt_host: impossible d'ouvrir %s\n", path); return -1; }
    size_t n = fread(buf, 1, sizeof buf, f);
    fclose(f);
    size_t need = n == MT_DMP_SIZE ? 0x2000 : mt_m65_ram_bytes(buf, n);
    uint32_t have = h.mt.tanram && h.mt.ram_size >= 0x2000 ? MT_RAM_MAX : h.mt.ram_size;   /* contiguë depuis $0000 */
    if (need && have < need)
        fprintf(stderr, "mt_host: %s demande %zu octets de RAM (%u présents : --tanex, --ram, --tanram)\n",
                path, need, (unsigned)have);
    mt_cpu_regs r;
    if (mt_snapshot_load(&h.mt, buf, n, &r)) { fprintf(stderr, "mt_host: %s : format inconnu\n", path); return -1; }
    if (boot) {                                   /* comme le firmware : amorce puis reset du 6502 */
        mt_snapshot_arm_boot(&h.mt, &r, stub);
        return 0;
    }
    h.cpu.PC = r.pc; h.cpu.P = r.p | 0x30; h.cpu.A = r.a; h.cpu.X = r.x; h.cpu.Y = r.y; h.cpu.S = r.s;
    /* MAME (m6502_device::state_import) lit le premier opcode dès que le PC est posé, sans cycle :
     * ce premier accès ne fait pas avancer le temps. P reçoit les bits B et E (4 et 5). */
    h.free_fetch = true;
    return 0;
}

/* WAV 8 bits mono : en-tête réécrit à la fin avec la longueur. */
#define WAV_RATE 22050u
static FILE *wav;
static uint32_t wav_samples;

static void on_sample(uint8_t sample, void *user)
{
    (void)user;
    if (wav) { fputc(sample, wav); wav_samples++; }
}

static void wav_header(FILE *f, uint32_t n)
{
    uint8_t h[44];
    memcpy(h, "RIFF", 4);
    uint32_t v = 36 + n; memcpy(h + 4, &v, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    v = 16; memcpy(h + 16, &v, 4);
    uint16_t w = 1; memcpy(h + 20, &w, 2);          /* PCM */
    w = 1; memcpy(h + 22, &w, 2);                   /* mono */
    v = WAV_RATE; memcpy(h + 24, &v, 4);
    memcpy(h + 28, &v, 4);                          /* octets par seconde */
    w = 1; memcpy(h + 32, &w, 2);
    w = 8; memcpy(h + 34, &w, 2);
    memcpy(h + 36, "data", 4);
    memcpy(h + 40, &n, 4);
    fwrite(h, 1, sizeof h, f);
}

static int write_vdu_ppm(const char *path, unsigned frame)
{
    static uint8_t px[TT_W];
    bool bottom[TT_ROWS];
    FILE *f = fopen(path, "wb");
    if (!f) return -1;
    tt_init();
    tt_frame_rows(&h.mt.cvdu, bottom);
    fprintf(f, "P6\n%d %d\n255\n", TT_W, TT_H);
    for (int y = 0; y < TT_H; y++) {
        tt_render_line(&h.mt.cvdu, bottom, y, frame, px);
        for (int x = 0; x < TT_W; x++) {
            uint8_t c = px[x];
            fputc(c & 1 ? 255 : 0, f); fputc(c & 2 ? 255 : 0, f); fputc(c & 4 ? 255 : 0, f);
        }
    }
    return fclose(f);
}

/* Texte de la Colour VDU : R6 rangées de R1 caractères depuis R12-R13 (codes de contrôle -> espace). */
/* ---- Cassette : WAV en flux par neo_storage (src/wavfile.c, comme sur la carte) ---- */

static mt_tape tape;
static neo_file_t tape_in_file, tape_out_file;
static wv_reader tape_in;
static wv_writer tape_out;
static bool tape_failed;
#define TAPE_OUT_RATE 44100u

static int write_vdu_text(const char *path)
{
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    const mpvdu *v = &h.mt.cvdu;
    unsigned addr = mv_start(v);
    for (int r = 0; r < (v->reg[6] & 0x7F); r++) {
        for (int c = 0; c < v->reg[1]; c++) {
            uint8_t ch = v->ram[addr++ & (MV_SIZE - 1)] & 0x7F;
            fputc(ch < 0x20 || ch == 0x7F ? ' ' : ch, f);
        }
        fputc('\n', f);
    }
    return fclose(f);
}

/* Disquettes TANDOS : images .img ouvertes par neo_storage (src/disks.c, comme sur la carte), lues et
 * écrites en flux (écritures immédiates) ; --disk-ro : lecture seule. */
static dk_set disks;
static int disk_spt[TD_UNITS];
static bool disk_ro[TD_UNITS];

static int load_disk(int unit, const char *path)
{
    if (dk_insert(&disks, unit, path, disk_ro[unit], disk_spt[unit])) return 0;
    fprintf(stderr, "mt_host: %s : absent ou de géométrie inconnue (35 à 80 pistes de 9 ou 10 secteurs de 256)\n", path);
    return -1;
}

static neo_tnfs_t tnfs;
static neo_tnfs_udp_t tnfs_udp;

static int mount_net(const char *server)
{
    char host[128];
    uint16_t port = NEO_TNFS_PORT;
    snprintf(host, sizeof host, "%s", server);
    char *colon = strrchr(host, ':');
    if (colon) { *colon = 0; port = (uint16_t)atoi(colon + 1); }
    if (!neo_tnfs_udp_open(&tnfs_udp, host, port)) { fprintf(stderr, "mt_host: %s : adresse inconnue\n", server); return -1; }
    neo_tnfs_init(&tnfs, neo_tnfs_udp_xfer, &tnfs_udp);
    tnfs.sleep = neo_tnfs_udp_sleep;
    if (!neo_tnfs_mount(&tnfs, "/", 0, 0)) { fprintf(stderr, "mt_host: serveur TNFS %s muet\n", server); return -1; }
    neo_storage_set(NEO_VOL_NET, "Réseau", &neo_storage_tnfs_ops, &tnfs);
    return 0;
}

static void usage(void)
{
    fprintf(stderr,
        "usage : mt_host [options]\n"
        "  --rom F            ROM moniteur 2 Ko (défaut roms/mt65/tanbug_orig.k3)\n"
        "  --charset F        jeu de caractères 2 Ko (défaut roms/mt65/charset.rom)\n"
        "  --ram N            taille RAM en octets depuis $0000 (défaut 1024)\n"
        "  --tanex F          ajoute TANEX avec la ROM F (14 Ko, $C000-$F7FF) ; RAM portée à $2000\n"
        "  --tanram           ajoute TANRAM : 40 Ko de RAM en $2000-$BBFF\n"
        "  --load F           charge un instantané .dmp/.m65 au cycle 0 (registres CPU compris, sans reset)\n"
        "  --no-keyboard      pas de clavier : $BFF3 lit $7F (comme MAME -keyboard \"\")\n"
        "  --sound            carte son Bulldog (2 x AY-3-8910 en $BC00-$BC03)\n"
        "  --colour-vdu       Colour VDU de Mousepacket ($A000-$A7FF, MC6845)\n"
        "  --tandos F         carte TANDOS avec la ROM F (4 Ko : DBASIC $A800, TANDOS $B000), WD1793 en $BF90\n"
        "  --disk U[/S]:F     disquette .img F dans l'unité TANDOS U (0-7 = lecteur x 2 + face), S = 9 ou 10\n"
        "                     secteurs par piste (défaut : d'après la taille) ; implique TANDOS\n"
        "                     écritures immédiates dans F ; F = net:/NOM : fichier du serveur TNFS (--net)\n"
        "  --disk-ro U[/S]:F  même chose, en lecture seule\n"
        "  --net HÔTE[:PORT]  monte le serveur TNFS (UDP, port 16384 par défaut) en volume net:\n"
        "  --wav F            sortie de la carte son en WAV (22 050 Hz, 8 bits, mono) ; implique --sound\n"
        "  --tape-in F        cassette (WAV PCM 8/16 bits) lue sur CB2 de la VIA n° 1 (TANEX)\n"
        "  --tap F            cassette rapide : fichier .TAP chargé directement en RAM, sans lancement\n"
        "  --tape-at C        départ de la bande au cycle C (défaut 0)\n"
        "  --tape-speed N     lecture à N %% : 100 (défaut) ou 50 (bande enregistrée à 1,5 MHz)\n"
        "  --hex F            listing .HEX annoté (blocs entre accolades) chargé en RAM, sans lancement\n"
        "  --tape-out F       enregistre PB7 de la VIA n° 1 (sortie cassette) en WAV 16 bits 44 100 Hz\n"
        "  --ay-log F         journal des écritures $BC00-$BC03 (cycle adresse valeur)\n"
        "  --io-log F         journal des accès $BF00-$BFFF (cycle R|W adresse valeur ; cf. tests/mame/io_log.lua)\n"
        "  --load-boot F      instantané démarré comme sur la carte : reset puis amorce en $BF00\n"
        "  --cycles N         cycles à exécuter (défaut 2000000)\n"
        "  --type-at C:TEXTE  frappe TEXTE à partir du cycle C (\\n = RETURN) ; répétable (8 au plus)\n"
        "  --screen-text F    écran final en texte (32x16)\n"
        "  --screenshot F     écran final en PGM 256x256\n"
        "  --screenshot-vdu F écran de la Colour VDU en PPM 768x500 (8 couleurs)\n"
        "  --vdu-text F       texte de la Colour VDU (R6 rangées de R1 caractères)\n"
        "  --trace F          trace par instruction\n"
        "  --dump-ram F       RAM $0000-$FFFF finale (lecture sans effet de bord)\n");
}

int main(int argc, char **argv)
{
    const char *rom_path = "roms/mt65/tanbug_orig.k3", *cs_path = "roms/mt65/charset.rom";
    const char *text_out = NULL, *pgm_out = NULL, *trace_out = NULL, *dump_out = NULL, *vdu_out = NULL;
    const char *tanex_path = NULL, *load_path = NULL, *boot_path = NULL;
    bool no_keyboard = false, sound = false, colour_vdu = false, tanram = false;
    const char *net_server = NULL;
    const char *tandos_path = NULL, *vdu_text_out = NULL, *disk_arg[TD_UNITS] = { 0 };
    const char *wav_path = NULL, *tape_in_path = NULL, *tape_out_path = NULL, *tap_path = NULL, *hex_path = NULL;
    uint64_t tape_at = 0;
    bool tape_half = false;
    const char *key_text[8];
    uint64_t key_at[8];
    int key_n = 0;
    uint64_t cycles = 2000000;
    uint32_t ram = 0x400;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!strcmp(a, "--no-keyboard")) { no_keyboard = true; continue; }
        if (!strcmp(a, "--sound")) { sound = true; continue; }
        if (!strcmp(a, "--colour-vdu")) { colour_vdu = true; continue; }
        if (!strcmp(a, "--tanram")) { tanram = true; continue; }
        if (!v && strcmp(a, "--help") != 0) { usage(); return 2; }
        if      (!strcmp(a, "--rom"))         rom_path = v;
        else if (!strcmp(a, "--charset"))     cs_path = v;
        else if (!strcmp(a, "--ram"))         ram = (uint32_t)strtoul(v, NULL, 0);
        else if (!strcmp(a, "--tanex"))       tanex_path = v;
        else if (!strcmp(a, "--load"))        load_path = v;
        else if (!strcmp(a, "--load-boot"))   boot_path = v;
        else if (!strcmp(a, "--wav"))         { wav_path = v; sound = true; }
        else if (!strcmp(a, "--tape-in"))     tape_in_path = v;
        else if (!strcmp(a, "--tap"))         tap_path = v;
        else if (!strcmp(a, "--hex"))         hex_path = v;
        else if (!strcmp(a, "--tape-out"))    tape_out_path = v;
        else if (!strcmp(a, "--tape-at"))     tape_at = strtoull(v, NULL, 0);
        else if (!strcmp(a, "--tape-speed")) {
            if (strcmp(v, "100") && strcmp(v, "50")) { usage(); return 2; }
            tape_half = v[0] == '5';
        }
        else if (!strcmp(a, "--ay-log"))      { ay_log = fopen(v, "w"); if (!ay_log) return 1; }
        else if (!strcmp(a, "--io-log"))      { io_log = fopen(v, "w"); if (!io_log) return 1; }
        else if (!strcmp(a, "--cycles"))      cycles = strtoull(v, NULL, 0);
        else if (!strcmp(a, "--screen-text")) text_out = v;
        else if (!strcmp(a, "--screenshot"))  pgm_out = v;
        else if (!strcmp(a, "--screenshot-vdu")) vdu_out = v;
        else if (!strcmp(a, "--vdu-text"))   vdu_text_out = v;
        else if (!strcmp(a, "--tandos"))     tandos_path = v;
        else if (!strcmp(a, "--net"))        net_server = v;
        else if (!strcmp(a, "--disk") || !strcmp(a, "--disk-ro")) {
            int u = v[0] - '0', spt = 0;
            const char *f = v + 1;
            if (*f == '/') { spt = (int)strtol(f + 1, (char **)&f, 10); if (spt != 9 && spt != 10) { usage(); return 2; } }
            if (u < 0 || u > 7 || *f != ':') { usage(); return 2; }
            disk_arg[u] = f + 1;
            disk_spt[u] = spt;
            disk_ro[u] = a[6] == '-';
        }
        else if (!strcmp(a, "--trace"))       trace_out = v;
        else if (!strcmp(a, "--dump-ram"))    dump_out = v;
        else if (!strcmp(a, "--type-at")) {
            char *end;
            if (key_n == 8) { usage(); return 2; }
            key_at[key_n] = strtoull(v, &end, 0);
            if (*end != ':') { usage(); return 2; }
            key_text[key_n++] = end + 1;
        } else { usage(); return 2; }
        i++;
    }

    uint8_t rom[MT_ROM_SIZE], cs[MT_CHARSET_SIZE];
    if (load_file(rom_path, rom, sizeof rom) || load_file(cs_path, cs, sizeof cs))
        return 1;
    mt_init(&h.mt, rom, cs, ram);
    h.mt.kbd_absent = no_keyboard;
    if (tanram)
        mt_enable_tanram(&h.mt);
    if (colour_vdu)
        mt_enable_colour_vdu(&h.mt);
    if (sound) {
        if (wav_path) {
            wav = fopen(wav_path, "wb");
            if (!wav) { fprintf(stderr, "mt_host: impossible de créer %s\n", wav_path); return 1; }
            wav_header(wav, 0);
        }
        mt_enable_sound(&h.mt, WAV_RATE * 256u, on_sample, NULL);
    }
    if (tanex_path) {
        static uint8_t trom[MT_TANEX_ROM_SIZE];
        if (load_file(tanex_path, trom, sizeof trom))
            return 1;
        mt_enable_tanex(&h.mt, trom);
    }
    neo_storage_set(NEO_VOL_USB, "Dossier", &neo_storage_posix_ops, "");
    if (net_server && mount_net(net_server))
        return 1;
    if (tap_path) {                             /* .TAP : contenu logique d'un fichier XBUG, chargé en RAM */
        neo_file_t f;
        tap_info ti;
        bool ok = neo_file_open_path(&f, tap_path, NEO_READ) && tap_load_stream(&h.mt, neo_file_read_cb, &f, f.size, &ti);
        neo_file_close(&f);
        if (!ok) { fprintf(stderr, "mt_host: %s : .TAP illisible ou incohérent\n", tap_path); return 1; }
        fprintf(stderr, "mt_host: « %s » chargé en %04X-%04X\n", ti.name, ti.start, ti.end);
    }
    if (hex_path) {                             /* listing .HEX : chargé en RAM, sans lancement */
        neo_file_t f;
        hex_info hi;
        if (!neo_file_open_path(&f, hex_path, NEO_READ)) { fprintf(stderr, "mt_host: %s : illisible\n", hex_path); return 1; }
        hex_status st = hex_load_stream(&h.mt, neo_file_read_cb, &f, f.size, &hi);
        neo_file_close(&f);
        if (st != HEX_OK) {
            fprintf(stderr, "mt_host: %s : %s (ligne %u)\n", hex_path, hex_status_text(st), (unsigned)hi.line);
            return 1;
        }
        fprintf(stderr, "mt_host: %s : %u octets chargés en %04X-%04X\n", hex_path, (unsigned)hi.bytes, hi.first, hi.last);
    }
    tp_init(&tape);
    tp_set_half(&tape, tape_half);
    if (tape_in_path || tape_out_path) {
        if (!h.mt.tanex) { fprintf(stderr, "mt_host: la cassette demande --tanex\n"); return 1; }
        mt_attach_tape(&h.mt, &tape);
    }
    if (tape_in_path) {
        if (!neo_file_open_path(&tape_in_file, tape_in_path, NEO_READ) ||
            !wv_open(&tape_in, neo_file_read_cb, &tape_in_file, tape_in_file.size)) {
            fprintf(stderr, "mt_host: %s : WAV PCM 8 ou 16 bits attendu\n", tape_in_path);
            return 1;
        }
        tp_insert(&tape, wv_sample, &tape_in, tape_in.rate);
    }
    if (tape_out_path) {
        if (!neo_file_open_path(&tape_out_file, tape_out_path, NEO_WRITE | NEO_CREATE) ||
            !wv_create(&tape_out, neo_file_write_cb, &tape_out_file, TAPE_OUT_RATE)) {
            fprintf(stderr, "mt_host: impossible de créer %s\n", tape_out_path);
            return 1;
        }
        tp_record(&tape, wv_put, &tape_out, TAPE_OUT_RATE);
    }
    bool any_disk = false;
    for (int d = 0; d < TD_UNITS; d++) any_disk |= disk_arg[d] != NULL;
    if (tandos_path || any_disk) {
        static tandos td;
        static uint8_t drom[TD_ROM_SIZE];
        if (load_file(tandos_path ? tandos_path : "roms/tandos.rom", drom, sizeof drom))
            return 1;
        mt_enable_tandos(&h.mt, &td, drom);
        dk_init(&disks, &td);
        for (int d = 0; d < TD_UNITS; d++)
            if (disk_arg[d] && load_disk(d, disk_arg[d]))
                return 1;
    }
    cpu_init(&h.cpu, bus_read, bus_write, &h);
    /* Instantané : appliqué au cycle 0 à la place de la séquence de reset, comme MAME (délai nul). */
    if (load_path) {
        if (load_snapshot(load_path, false))
            return 1;
    } else {
        if (boot_path && load_snapshot(boot_path, true))
            return 1;
        cpu_reset(&h.cpu);
    }

    FILE *trace = trace_out ? fopen(trace_out, "w") : NULL;
    /* Frappes dans l'ordre de leur cycle de départ. */
    for (int i = 1; i < key_n; i++)
        for (int j = i; j > 0 && key_at[j] < key_at[j - 1]; j--) {
            uint64_t t = key_at[j]; key_at[j] = key_at[j - 1]; key_at[j - 1] = t;
            const char *p = key_text[j]; key_text[j] = key_text[j - 1]; key_text[j - 1] = p;
        }
    int key_i = 0;
    const char *keys = key_n ? key_text[0] : NULL;
    uint64_t next_key = key_n ? key_at[0] : 0;

    while (h.cpu.cycles < cycles) {
        if (tape.read && !tape.playing && !tape.ended && h.cpu.cycles >= tape_at) tp_play(&tape);
        if (keys && !*keys && key_i + 1 < key_n) {       /* texte suivant */
            keys = key_text[++key_i];
            if (next_key < key_at[key_i]) next_key = key_at[key_i];
        }
        if (keys && *keys && h.cpu.cycles >= next_key && !h.mt.kbd_int) {
            char c = *keys++;
            if (c == '\\' && *keys == 'n') { c = '\r'; keys++; }
            else if (c == '\n') c = '\r';
            mt_key(&h.mt, (uint8_t)c);
            next_key = h.cpu.cycles + KEY_INTERVAL;
        }
        cpu_set_irq(&h.cpu, mt_irq(&h.mt));
        if (trace)
            fprintf(trace, "%04X A=%02X X=%02X Y=%02X S=%02X P=%02X c=%llu\n",
                    h.cpu.PC, h.cpu.A, h.cpu.X, h.cpu.Y, h.cpu.S, h.cpu.P,
                    (unsigned long long)h.cpu.cycles);
        cpu_step(&h.cpu);
        if (h.nmi) { h.nmi = false; cpu_trigger_nmi(&h.cpu); }
        if (h.cpu.stopped) { fprintf(stderr, "mt_host: STP à $%04X\n", h.cpu.PC); break; }
    }
    if (trace) fclose(trace);
    if (ay_log) fclose(ay_log);
    if (io_log) fclose(io_log);
    if (tape_out_file.h && (!wv_close(&tape_out) || !neo_file_close(&tape_out_file))) {
        fprintf(stderr, "mt_host: écriture de la cassette impossible\n");
        tape_failed = true;
    }
    neo_file_close(&tape_in_file);
    if (wav) {
        fseek(wav, 0, SEEK_SET);
        wav_header(wav, wav_samples);
        fclose(wav);
    }

    int rc = tape_failed ? 1 : 0;
    if (text_out && write_screen_text(text_out)) rc = 1;
    if (pgm_out && write_pgm(pgm_out)) rc = 1;
    if (vdu_out) {
        if (!h.mt.colour_vdu) { fprintf(stderr, "mt_host: --screenshot-vdu demande --colour-vdu\n"); rc = 1; }
        else if (write_vdu_ppm(vdu_out, (unsigned)(h.cpu.cycles / 15000))) rc = 1;   /* ~50 images/s */
    }
    if (vdu_text_out) {
        if (!h.mt.colour_vdu) { fprintf(stderr, "mt_host: --vdu-text demande --colour-vdu\n"); rc = 1; }
        else if (write_vdu_text(vdu_text_out)) rc = 1;
    }
    if (h.mt.disk) {
        if (!wd1793_flush(&h.mt.disk->fdc)) rc = 1;
        for (int d = 0; d < TD_UNITS; d++)
            if (dk_failed(&disks, d)) { fprintf(stderr, "mt_host: unité %d : erreur d'accès à l'image\n", d); rc = 1; }
        dk_eject_all(&disks);
    }
    if (tnfs.mounted) {
        neo_tnfs_umount(&tnfs);
        neo_tnfs_udp_close(&tnfs_udp);
    }
    if (dump_out) {
        FILE *f = fopen(dump_out, "wb");
        if (!f) rc = 1;
        else {
            for (uint32_t a = 0; a < 0x10000; a++) fputc(mt_peek(&h.mt, (uint16_t)a), f);
            fclose(f);
        }
    }
    if (keys && (*keys || key_i + 1 < key_n)) { fprintf(stderr, "mt_host: frappe incomplète (reste « %s »)\n", keys); rc = 1; }
    return rc;
}
