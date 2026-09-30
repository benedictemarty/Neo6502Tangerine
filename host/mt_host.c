/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * mt_host : Microtan 65 sur PC, headless.
 * CPU : cœur 65C02 de Phosphoneo (validé SingleStepTests), un accès bus par cycle.
 * Machine : cœur portable src/microtan.c.
 */
#include "cpu/cpu65c02.h"
#include "../src/microtan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define KEY_INTERVAL 20000      /* cycles minimum entre deux touches (~27 ms à 750 kHz) */

typedef struct {
    mt_machine  mt;
    cpu65c02_t  cpu;
    bool        nmi;            /* NMI retardée arrivée à échéance */
} host_t;

static host_t h;

static uint8_t bus_read(void *ctx, uint16_t addr)
{
    host_t *hs = ctx;
    if (mt_tick(&hs->mt, 1)) hs->nmi = true;
    return mt_read(&hs->mt, addr);
}

static void bus_write(void *ctx, uint16_t addr, uint8_t value)
{
    host_t *hs = ctx;
    if (mt_tick(&hs->mt, 1)) hs->nmi = true;
    mt_write(&hs->mt, addr, value);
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

static void usage(void)
{
    fprintf(stderr,
        "usage : mt_host [options]\n"
        "  --rom F            ROM moniteur 2 Ko (défaut roms/mt65/tanbug_orig.k3)\n"
        "  --charset F        jeu de caractères 2 Ko (défaut roms/mt65/charset.rom)\n"
        "  --ram N            taille RAM en octets depuis $0000 (défaut 1024)\n"
        "  --tanex F          ajoute TANEX avec la ROM F (14 Ko, $C000-$F7FF) ; RAM portée à $2000\n"
        "  --cycles N         cycles à exécuter (défaut 2000000)\n"
        "  --type-at C:TEXTE  frappe TEXTE à partir du cycle C (\\n = RETURN) ; répétable (8 au plus)\n"
        "  --screen-text F    écran final en texte (32x16)\n"
        "  --screenshot F     écran final en PGM 256x256\n"
        "  --trace F          trace par instruction\n"
        "  --dump-ram F       RAM $0000-$FFFF finale (lecture sans effet de bord)\n");
}

int main(int argc, char **argv)
{
    const char *rom_path = "roms/mt65/tanbug_orig.k3", *cs_path = "roms/mt65/charset.rom";
    const char *text_out = NULL, *pgm_out = NULL, *trace_out = NULL, *dump_out = NULL;
    const char *tanex_path = NULL;
    const char *key_text[8];
    uint64_t key_at[8];
    int key_n = 0;
    uint64_t cycles = 2000000;
    uint32_t ram = 0x400;

    for (int i = 1; i < argc; i++) {
        const char *a = argv[i], *v = i + 1 < argc ? argv[i + 1] : NULL;
        if (!v && strcmp(a, "--help") != 0) { usage(); return 2; }
        if      (!strcmp(a, "--rom"))         rom_path = v;
        else if (!strcmp(a, "--charset"))     cs_path = v;
        else if (!strcmp(a, "--ram"))         ram = (uint32_t)strtoul(v, NULL, 0);
        else if (!strcmp(a, "--tanex"))       tanex_path = v;
        else if (!strcmp(a, "--cycles"))      cycles = strtoull(v, NULL, 0);
        else if (!strcmp(a, "--screen-text")) text_out = v;
        else if (!strcmp(a, "--screenshot"))  pgm_out = v;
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
    if (tanex_path) {
        static uint8_t trom[MT_TANEX_ROM_SIZE];
        if (load_file(tanex_path, trom, sizeof trom))
            return 1;
        mt_enable_tanex(&h.mt, trom);
    }
    cpu_init(&h.cpu, bus_read, bus_write, &h);
    cpu_reset(&h.cpu);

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

    int rc = 0;
    if (text_out && write_screen_text(text_out)) rc = 1;
    if (pgm_out && write_pgm(pgm_out)) rc = 1;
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
