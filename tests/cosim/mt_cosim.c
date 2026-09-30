/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * mt_cosim : le firmware RP2040 (pico/microtan.elf) exécuté sur libemul (émulateur RP2040),
 * face au cœur 65C02 de Phosphoneo, à travers le bus bit-bang (cosim_bb de Phosphoneo).
 *
 *   mt_cosim microtan.elf CYCLES [--type-at C:TEXTE] [--dump-ram F] [--screen-text F]
 *
 * La RAM 6502 est lue dans la SRAM émulée (state + diag_layout[0], exportés par le firmware) ;
 * --dump-ram écrit $0000-$1FFF.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu/cpu65c02.h"
#include "neo/cosim_bb.h"

#define KEY_INTERVAL 25000      /* le firmware délivre les touches une à une (file de 16) */

static cpu65c02_t cpu;
static uint8_t rd(void *u, uint16_t a) { (void)u; return cosim_bb_read(a); }
static void wr(void *u, uint16_t a, uint8_t v) { (void)u; cosim_bb_write(a, v); }

int main(int argc, char **argv)
{
    if (argc < 3) {
        fprintf(stderr, "usage : mt_cosim microtan.elf CYCLES [--type-at C:TEXTE] [--dump-ram F] [--screen-text F]\n");
        return 2;
    }
    const char *elf = argv[1], *keys = NULL, *dump = NULL, *text = NULL;
    unsigned long long cycles = strtoull(argv[2], NULL, 0), keys_at = 0;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--dump-ram")) dump = argv[i + 1];
        else if (!strcmp(argv[i], "--screen-text")) text = argv[i + 1];
        else if (!strcmp(argv[i], "--type-at")) {
            char *end;
            keys_at = strtoull(argv[i + 1], &end, 0);
            if (*end != ':') return 2;
            keys = end + 1;
        } else return 2;
    }

    if (cosim_bb_init(elf, 0, 0, 0, 0) != 0) return 1;
    if (cosim_bb_boot(100000000L) != 0) return 1;
    cpu_init(&cpu, rd, wr, NULL);
    cpu_reset(&cpu);

    unsigned long long next_key = keys_at;
    while (cpu.cycles < cycles) {
        if (keys && *keys && cpu.cycles >= next_key) {
            int c = *keys++;
            if (c == '\\' && *keys == 'n') { c = '\r'; keys++; }
            else if (c == '\n') c = '\r';
            cosim_bb_key_ascii(c, 1);
            cosim_bb_key_ascii(c, 0);
            next_key = cpu.cycles + KEY_INTERVAL;
        }
        if (cosim_bb_take_reset()) cpu_reset(&cpu);
        if (cosim_bb_take_nmi()) cpu_trigger_nmi(&cpu);
        cpu_set_irq(&cpu, cosim_bb_irq_line());
        if (cpu_step(&cpu) == 0) cpu.cycles++;
    }
    cosim_bb_stats(stderr);

    if (dump) {
        FILE *f = fopen(dump, "wb");
        if (!f) return 1;
        for (unsigned a = 0; a < 0x2000; a++) fputc(cosim_bb_peek_ram((uint16_t)a), f);   /* RAM de base + TANEX */
        fclose(f);
    }
    if (text) {
        FILE *f = fopen(text, "w");
        if (!f) return 1;
        for (int r = 0; r < 16; r++) {
            for (int c = 0; c < 32; c++) {
                uint8_t v = cosim_bb_peek_ram((uint16_t)(0x200 + r * 32 + c));
                fputc(v >= 0x20 && v < 0x7F ? v : '.', f);
            }
            fputc('\n', f);
        }
        fclose(f);
    }
    return 0;
}
