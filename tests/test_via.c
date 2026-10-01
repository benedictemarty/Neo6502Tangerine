/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Tests de la VIA unique du socle (src/chips/via6522.c de reload-emulator) telle que le Microtan l'emploie :
 * réglages de mise sous tension comme MAME, exigences de Tangerine (critères d'acceptation de la VIA unique,
 * docs/FUSION-ORIC-TELESTRAT.md de reload). Le calage fin des timers est vérifié par les tests VICE du socle
 * et, côté Microtan, par le golden MAME (tests/test_golden_mame.sh).
 */
#include "../src/microtan.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, passes;

#define CHECK(cond) do { \
    if (cond) passes++; \
    else { failures++; printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static mt_machine m;
static uint8_t rom[MT_ROM_SIZE], charset[MT_CHARSET_SIZE];

static void setup(void)
{
    mt_init(&m, rom, charset, 0x400);
    mt_enable_tanex(&m, NULL);
}

static uint16_t t1(void) { return (uint16_t)(mt_read(&m, 0xBFC4) | mt_read(&m, 0xBFC5) << 8); }
static uint16_t t2(void) { return (uint16_t)(mt_read(&m, 0xBFC8) | mt_read(&m, 0xBFC9) << 8); }

static void test_power_on(void)
{
    setup();
    /* Latch T1 à $B5F3 (MAME, device_start : relevé sur un VIC-20), latch T2 à $FF. */
    CHECK(mt_read(&m, 0xBFC6) == 0xF3 && mt_read(&m, 0xBFC7) == 0xB5);
    CHECK(mt_read(&m, 0xBFE6) == 0xF3 && mt_read(&m, 0xBFE7) == 0xB5);
    /* Compteurs en marche dès la mise sous tension, sans interruption (MAME ; mooncresta les lit). */
    uint16_t a = t1(), b = t2();
    mt_tick(&m, 100);
    uint16_t a2 = t1(), b2 = t2();
    CHECK((uint16_t)(a - a2) >= 100 && (uint16_t)(a - a2) <= 104);
    CHECK((uint16_t)(b - b2) >= 100 && (uint16_t)(b - b2) <= 104);
    mt_tick(&m, 70000);
    CHECK(!mt_irq(&m) && (mt_read(&m, 0xBFCD) & 0x60) == 0);
    CHECK(mt_read(&m, 0xBFCE) == 0x80 && mt_read(&m, 0xBFC1) == 0xFF);
}

static void test_reset_keeps_latches(void)
{
    setup();
    mt_write(&m, 0xBFC6, 0x34);
    mt_write(&m, 0xBFC7, 0x12);
    mt_write(&m, 0xBFCB, 0x40);
    mt_write(&m, 0xBFCE, 0xC0);
    mt_reset(&m);
    CHECK(mt_read(&m, 0xBFC6) == 0x34 && mt_read(&m, 0xBFC7) == 0x12);   /* fiche Rockwell */
    CHECK(mt_read(&m, 0xBFCB) == 0x00 && mt_read(&m, 0xBFCE) == 0x80);   /* ACR, IER remis à 0 */
    uint16_t a = t1();
    mt_tick(&m, 50);
    CHECK(t1() != a);                                          /* compteurs toujours en marche */
}

static void test_t1_irq_and_peek(void)
{
    setup();
    mt_write(&m, 0xBFCE, 0xC0);                                /* IER : T1 */
    mt_write(&m, 0xBFC4, 20);
    mt_write(&m, 0xBFC5, 0);                                   /* monostable de 20 */
    int at = -1;
    for (int c = 1; c <= 40 && at < 0; c++) { mt_tick(&m, 1); if (mt_irq(&m)) at = c; }
    CHECK(at >= 20 && at <= 24);                               /* N + 1 à N + 3 selon la convention */
    CHECK(mt_peek(&m, 0xBFCD) & 0x40);
    CHECK(mt_peek(&m, 0xBFC4) == mt_peek(&m, 0xBFC4));
    CHECK(mt_irq(&m));                                         /* peek ne lève pas le drapeau */
    (void)mt_read(&m, 0xBFC4);                                 /* lecture de T1CL : acquitte */
    CHECK(!mt_irq(&m) && !(mt_peek(&m, 0xBFCD) & 0x40));
}

static void test_pb7_square(void)
{
    setup();
    mt_write(&m, 0xBFCB, 0xC0);                                /* T1 en roue libre, carré sur PB7 */
    mt_write(&m, 0xBFC4, 10);
    mt_write(&m, 0xBFC5, 0);
    int changes = 0;
    bool prev = via_get_pb7(&m.via[0]);
    for (int c = 0; c < 120; c++) {
        mt_tick(&m, 1);
        bool now = via_get_pb7(&m.via[0]);
        if (now != prev) { changes++; prev = now; }
    }
    CHECK(changes >= 9 && changes <= 11);                      /* demi-période de 12 cycles (N + 2) */
}

static void test_cb2_input(void)
{
    setup();
    CHECK(m.via[0].cb2_in);                                    /* repos haut (MAME : write_cb2(1)) */
    mt_write(&m, 0xBFCC, 0x60);                                /* CB2 entrée indépendante, front montant */
    via_set_cb2_input(&m.via[0], false);
    CHECK(!(mt_peek(&m, 0xBFCD) & 0x08));
    via_set_cb2_input(&m.via[0], true);
    CHECK(mt_peek(&m, 0xBFCD) & 0x08);
    (void)mt_read(&m, 0xBFC0);                                 /* mode indépendant : ORB n'efface pas CB2 */
    CHECK(mt_peek(&m, 0xBFCD) & 0x08);
    mt_write(&m, 0xBFCC, 0x40);                                /* mode normal : la lecture d'ORB l'efface */
    via_set_cb2_input(&m.via[0], false);
    via_set_cb2_input(&m.via[0], true);
    (void)mt_read(&m, 0xBFC0);
    CHECK(!(mt_peek(&m, 0xBFCD) & 0x08));
}

int main(void)
{
    test_power_on();
    test_reset_keeps_latches();
    test_t1_irq_and_peek();
    test_pb7_square();
    test_cb2_input();
    printf("---- via6522 (socle) : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
