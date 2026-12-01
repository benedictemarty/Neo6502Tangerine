/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * mt_cosim : le firmware RP2040 (pico/microtan.elf) exécuté sur libemul (émulateur RP2040),
 * face au cœur 65C02 de Phosphoneo, à travers le bus bit-bang (cosim_bb de Phosphoneo).
 *
 *   mt_cosim microtan.elf CYCLES [--type-at C:TEXTE] [--hid-at C:CODE] [--dump-ram F] [--screen-text F]
 *
 * RESET suit le niveau de la broche (GPIO26), comme un vrai 65C02 : tant qu'elle est basse, des cycles
 * de bus sont produits sans exécuter d'instruction ; le 6502 démarre à sa remontée. La durée des impulsions
 * postérieures au démarrage est affichée à la fin (le vrai matériel en demande une longue : voir RESET_CYCLES).
 * --hid-at C:CODE : touche USB brute (hexadécimal, ex. 3A = F1) appuyée puis relâchée au cycle C.
 *
 * --reset-lecture A : au relâchement de RESET, deux lectures de l'adresse A (hexadécimal) avant le vecteur, comme
 * un vrai W65C02 qui relit l'adresse où il se trouvait (le 65C02 de Phosphoneo n'émet pas ces cycles).
 * --poke C:ADRESSE:VALEUR : mot de 32 bits écrit dans la mémoire du RP2040 au cycle C (16 au plus).
 * --mesure ADRESSE et --mesure-depuis C : coût de la fonction du bus (run_cycles) à partir du cycle C, estimé
 * instruction par instruction avec les durées du Cortex-M0+ (accès SIO en 1 cycle). La contention de la SRAM avec
 * la vidéo et les attentes de la flash ne sont pas modélisées : la carte coûte plus cher que cette estimation.
 * La RAM 6502 est lue dans la SRAM émulée (state + diag_layout[0], exportés par le firmware) ;
 * --dump-ram écrit $0000-$1FFF.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu/cpu65c02.h"
#include "emul_lib.h"
#include "neo/cosim_bb.h"
#include "pio.h"

#define PIN_RESET_BIT (1u << 26)

#define KEY_INTERVAL 25000      /* le firmware délivre les touches une à une (file de 16) */

/* ---- Mesure du coût de la boucle du bus (édition des liens avec --wrap=emul_step_once) ---- */

static emul_t *rp;                  /* émulateur utilisé par cosim_bb */
static uint32_t m_addr, m_ret, m_sp;
static int m_on, m_inside;
static uint64_t m_cycles, m_flash, m_batches, m_cycles_done, m_flash_done;

/* Durée d'une instruction Thumb sur Cortex-M0+, `taken` : le compteur ordinal a quitté la séquence. */
static unsigned insn_cycles(const cm0_t *c, uint16_t op, int taken)
{
    uint32_t a;
    unsigned n = (unsigned)__builtin_popcount(op & 0xFF);
    if ((op >> 11) == 0x09 || (op >> 12) == 0x9) return 2;                      /* LDR littéral, relatif à SP */
    if ((op >> 12) == 0x5) a = c->r[(op >> 3) & 7] + c->r[(op >> 6) & 7];
    else if ((op >> 13) == 0x3) a = c->r[(op >> 3) & 7] + ((op >> 6) & 31) * ((op & 0x1000) ? 1u : 4u);
    else if ((op >> 12) == 0x8) a = c->r[(op >> 3) & 7] + ((op >> 6) & 31) * 2u;
    else if ((op & 0xFE00) == 0xB400) return 1 + n + ((op >> 8) & 1);            /* PUSH */
    else if ((op & 0xFE00) == 0xBC00) return (op & 0x100) ? 4 + n : 1 + n;       /* POP (3 + N avec PC, N compris) */
    else if ((op >> 12) == 0xC) return 1 + n;                                    /* LDM, STM */
    else if ((op >> 12) == 0xD) return taken ? 2 : 1;
    else if ((op >> 11) == 0x1C) return 2;                                       /* B */
    else if ((op >> 11) >= 0x1D) return 3;                                       /* BL, MRS, MSR, DSB */
    else if ((op >> 8) == 0x47) return 2;                                        /* BX, BLX */
    else if (((op & 0xFF87) == 0x4687) || ((op & 0xFF87) == 0x4487)) return 2;   /* MOV PC, ADD PC */
    else return 1;
    return (a >> 28) == 0xD ? 1 : 2;
}

int __real_emul_step_once(emul_t *e);
int __wrap_emul_step_once(emul_t *e)
{
    rp = e;
    if (!m_on) return __real_emul_step_once(e);
    cm0_t *c = &e->cpu0;
    uint32_t pc = c->r[CM0_PC] & ~1u;
    if (!m_inside && pc == m_addr) {
        m_inside = 1;
        m_ret = c->r[CM0_LR] & ~1u;
        m_sp = c->r[CM0_SP];
    } else if (m_inside && pc == m_ret && c->r[CM0_SP] == m_sp) {
        m_inside = 0;
        m_batches++;
        m_cycles_done = m_cycles;           /* seuls les lots terminés comptent */
        m_flash_done = m_flash;
    }
    if (!m_inside) return __real_emul_step_once(e);
    uint16_t op = cm0_read16(c, pc);
    cm0_t before = *c;
    int rc = __real_emul_step_once(e);
    uint32_t size = (op >> 11) >= 0x1D ? 4 : 2;
    m_cycles += insn_cycles(&before, op, (c->r[CM0_PC] & ~1u) != pc + size);
    if ((pc >> 28) == 1) m_flash++;
    return rc;
}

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
    unsigned long long hid_at[8]; unsigned hid_code[8]; int hid_n = 0, hid_i = 0;
    unsigned long long poke_at[16]; uint32_t poke_addr[16], poke_val[16]; int poke_n = 0, poke_i = 0;
    unsigned long long measure_from = 0;
    long reset_read = -1;
    for (int i = 3; i + 1 < argc; i += 2) {
        if (!strcmp(argv[i], "--dump-ram")) dump = argv[i + 1];
        else if (!strcmp(argv[i], "--screen-text")) text = argv[i + 1];
        else if (!strcmp(argv[i], "--hid-at") && hid_n < 8) {
            char *end;
            hid_at[hid_n] = strtoull(argv[i + 1], &end, 0);
            if (*end != ':') return 2;
            hid_code[hid_n++] = (unsigned)strtoul(end + 1, NULL, 16);
        }
        else if (!strcmp(argv[i], "--mesure")) m_addr = (uint32_t)strtoul(argv[i + 1], NULL, 16) & ~1u;
        else if (!strcmp(argv[i], "--reset-lecture")) reset_read = (long)strtoul(argv[i + 1], NULL, 16) & 0xFFFF;
        else if (!strcmp(argv[i], "--mesure-depuis")) measure_from = strtoull(argv[i + 1], NULL, 0);
        else if (!strcmp(argv[i], "--poke") && poke_n < 16) {          /* dans l'ordre des cycles */
            char *end;
            poke_at[poke_n] = strtoull(argv[i + 1], &end, 0);
            if (*end != ':') return 2;
            poke_addr[poke_n] = (uint32_t)strtoul(end + 1, &end, 0);
            if (*end != ':') return 2;
            poke_val[poke_n++] = (uint32_t)strtoul(end + 1, NULL, 0);
        }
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
    int held = 0, released = 0;
    unsigned long long pulse = 0, pulses = 0, shortest = 0;     /* impulsions de RESET après le démarrage */
    while (cpu.cycles < cycles) {
        while (poke_i < poke_n && cpu.cycles >= poke_at[poke_i]) {
            cm0_write32(&rp->cpu0, poke_addr[poke_i], poke_val[poke_i]);
            poke_i++;
        }
        if (m_addr && cpu.cycles >= measure_from) m_on = 1;
        if (hid_i < hid_n && cpu.cycles >= hid_at[hid_i]) {
            cosim_bb_key((uint8_t)hid_code[hid_i], 1);
            cosim_bb_key((uint8_t)hid_code[hid_i], 0);
            hid_i++;
        }
        if (keys && *keys && cpu.cycles >= next_key) {
            int c = *keys++;
            if (c == '\\' && *keys == 'n') { c = '\r'; keys++; }
            else if (c == '\n') c = '\r';
            cosim_bb_key_ascii(c, 1);
            cosim_bb_key_ascii(c, 0);
            next_key = cpu.cycles + KEY_INTERVAL;
        }
        if (!(pio_gpio_get_out() & PIN_RESET_BIT)) {            /* RESET bas : 6502 arrêté, horloge servie */
            (void)cosim_bb_read(0xFFFF);
            (void)cosim_bb_take_reset();
            cpu.cycles++;
            held = 1;
            if (released) pulse++;
            continue;
        }
        released = 1;
        if (held) {                                             /* RESET relâché : séquence de reset */
            held = 0;
            if (reset_read >= 0) { (void)cosim_bb_read((uint16_t)reset_read); (void)cosim_bb_read((uint16_t)reset_read); }
            cpu_reset(&cpu);
        }
        if (pulse) {
            if (!pulses++ || pulse < shortest) shortest = pulse;
            pulse = 0;
        }
        (void)cosim_bb_take_reset();
        if (cosim_bb_take_nmi()) cpu_trigger_nmi(&cpu);
        cpu_set_irq(&cpu, cosim_bb_irq_line());
        if (cpu_step(&cpu) == 0) cpu.cycles++;
    }
    cosim_bb_stats(stderr);
    if (m_addr) {
        if (!m_batches) { fprintf(stderr, "MESURE : aucun lot complet\n"); return 1; }
        double bus = (double)m_batches * 15000.0;           /* BATCH_CYCLES du firmware */
        fprintf(stderr, "MESURE : %llu lot(s), %.1f cycles RP2040 estimés par cycle 6502, %.2f instructions en flash par cycle 6502\n",
                (unsigned long long)m_batches, (double)m_cycles_done / bus, (double)m_flash_done / bus);
    }
    if (pulses) fprintf(stderr, "RESET : %llu impulsion(s), la plus courte %llu cycles\n", pulses, shortest);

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
