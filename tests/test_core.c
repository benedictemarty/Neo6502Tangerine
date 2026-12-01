/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests unitaires du cœur Microtan (src/microtan.c). */
#include "../src/microtan.h"
#include "../src/snapshot.h"
#include "../src/hexfile.h"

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
    for (int i = 0; i < MT_ROM_SIZE; i++) rom[i] = (uint8_t)(i ^ 0x5A);
    for (int i = 0; i < MT_CHARSET_SIZE; i++) charset[i] = (uint8_t)i;
    mt_init(&m, rom, charset, 0x400);
}

static void test_ram(void)
{
    setup();
    mt_write(&m, 0x0000, 0x12);
    mt_write(&m, 0x03FF, 0x34);
    CHECK(mt_read(&m, 0x0000) == 0x12);
    CHECK(mt_read(&m, 0x03FF) == 0x34);
    mt_write(&m, 0x0400, 0x56);
    CHECK(mt_read(&m, 0x0400) == 0xFF);      /* bus ouvert au-delà de 1 Ko */
    CHECK(mt_read(&m, 0xC000) == 0xFF);
}

static void test_ram_size(void)
{
    mt_init(&m, rom, charset, 0x8000);
    mt_write(&m, 0x7FFF, 0xAB);
    CHECK(mt_read(&m, 0x7FFF) == 0xAB);
    mt_init(&m, rom, charset, 0x10);          /* bornée au minimum 1 Ko */
    CHECK(m.ram_size == 0x400);
    mt_init(&m, rom, charset, 0x10000);       /* bornée sous les E/S des cartes */
    CHECK(m.ram_size == MT_RAM_MAX);
}

static void test_rom(void)
{
    setup();
    CHECK(mt_read(&m, 0xF800) == rom[0]);
    CHECK(mt_read(&m, 0xFFFC) == rom[0x7FC]);
    mt_write(&m, 0xF800, (uint8_t)~rom[0]);
    CHECK(mt_read(&m, 0xF800) == rom[0]);     /* écriture ignorée */
}

static void test_chunky(void)
{
    setup();
    CHECK(!m.chunky);
    (void)mt_read(&m, 0xBFF0);
    CHECK(m.chunky);
    mt_write(&m, 0x0200, 0xFF);
    CHECK(m.chunky_cell[0] == 1);
    mt_write(&m, 0xBFF3, 0);
    CHECK(!m.chunky);
    mt_write(&m, 0x0201, 0xFF);
    CHECK(m.chunky_cell[1] == 0);
    CHECK(m.chunky_cell[0] == 1);             /* mémorisé par cellule */
    (void)mt_read(&m, 0xBFF4);                /* miroir de $BFF0 */
    CHECK(m.chunky);
    mt_write(&m, 0xBFFF, 0);                  /* miroir de $BFF3 */
    CHECK(!m.chunky);
}

static void test_keyboard(void)
{
    setup();
    CHECK(!mt_irq(&m));
    mt_key(&m, 'A');
    CHECK(mt_irq(&m));
    CHECK(mt_read(&m, 0xBFF3) == ('A' | 0x80));
    mt_write(&m, 0xBFF0, 0);
    CHECK(!mt_irq(&m));
    CHECK(mt_read(&m, 0xBFF3) == 'A');
    mt_key(&m, 0xC1);                         /* bit 7 ignoré */
    CHECK(mt_peek(&m, 0xBFF3) == ('A' | 0x80));
    mt_write(&m, 0xBFF0, 0);
    m.kbd_absent = true;                      /* connecteur vide (MAME) : $7F */
    CHECK(mt_peek(&m, 0xBFF3) == 0x7F);
}

static void test_nmi(void)
{
    setup();
    CHECK(!mt_tick(&m, 100));
    mt_write(&m, 0xBFF1, 0);
    CHECK(!mt_tick(&m, MT_NMI_DELAY - 1));
    CHECK(mt_tick(&m, 1));
    CHECK(!mt_tick(&m, 100));                 /* une seule NMI */
}

static void test_keypad_and_unused(void)
{
    setup();
    mt_write(&m, 0xBFF2, 0x0F);
    CHECK(m.keypad_col == 0x0F);
    CHECK(mt_read(&m, 0xBFF1) == 0xFF);
    CHECK(mt_read(&m, 0xBFF2) == 0xFF);
}

static void test_peek_no_side_effect(void)
{
    setup();
    (void)mt_peek(&m, 0xBFF0);
    CHECK(!m.chunky);
}

static void test_reset(void)
{
    setup();
    (void)mt_read(&m, 0xBFF0);
    mt_key(&m, 'X');
    mt_write(&m, 0xBFF1, 0);
    mt_write(&m, 0x0000, 0x77);
    mt_reset(&m);
    CHECK(!m.chunky && !mt_irq(&m) && !mt_tick(&m, 100));
    CHECK(mt_read(&m, 0x0000) == 0x77);       /* la RAM survit au reset */
}

static void test_render(void)
{
    static uint8_t px[MT_SCREEN_W * MT_SCREEN_H];
    setup();
    /* Caractère $41 en (0,0) : ligne r = charset[0x41*16 + r]. */
    mt_write(&m, 0x0200, 0x41);
    /* Cellule chunky en (1,0) : code %11100100 -> bandes 00,F0,0F,FF. */
    (void)mt_read(&m, 0xBFF0);
    mt_write(&m, 0x0201, 0xE4);
    /* Code >= $80 hors chunky en (2,0) : vide. */
    mt_write(&m, 0xBFF3, 0);
    mt_write(&m, 0x0202, 0x80);
    mt_render(&m, px);

    int ok = 1;
    for (int r = 0; r < 16; r++) {
        uint8_t bits = charset[0x41 * 16 + r];
        for (int x = 0; x < 8; x++)
            ok &= px[r * MT_SCREEN_W + x] == ((bits >> (7 - x)) & 1);
    }
    CHECK(ok);

    static const uint8_t band[4] = { 0x00, 0xF0, 0x0F, 0xFF };
    ok = 1;
    for (int r = 0; r < 16; r++)
        for (int x = 0; x < 8; x++)
            ok &= px[r * MT_SCREEN_W + 8 + x] == ((band[r / 4] >> (7 - x)) & 1);
    CHECK(ok);

    ok = 1;
    for (int r = 0; r < 16; r++)
        for (int x = 0; x < 8; x++)
            ok &= px[r * MT_SCREEN_W + 16 + x] == 0;
    CHECK(ok);

    /* Dernière cellule (31,15) en bas à droite. */
    mt_write(&m, 0x03FF, 0x41);
    mt_render(&m, px);
    CHECK(px[(15 * 16) * MT_SCREEN_W + 31 * 8 + 1] == ((charset[0x41 * 16] >> 6) & 1));
}

static void test_render_line(void)
{
    static uint8_t px[MT_SCREEN_W * MT_SCREEN_H];
    uint8_t line[MT_COLS];
    setup();
    for (int i = 0; i < MT_VRAM_SIZE; i++) {
        if (i == 100) (void)mt_read(&m, 0xBFF0);
        mt_write(&m, (uint16_t)(MT_VRAM_BASE + i), (uint8_t)(i * 7));
    }
    mt_render(&m, px);
    int ok = 1;
    for (int y = 0; y < MT_SCREEN_H; y++) {
        mt_render_line(&m, y, line);
        for (int x = 0; x < MT_SCREEN_W; x++)
            ok &= px[y * MT_SCREEN_W + x] == ((line[x >> 3] >> (7 - (x & 7))) & 1);
    }
    CHECK(ok);                                  /* mt_render = mt_render_line ligne à ligne */
}

static void test_tanex(void)
{
    static uint8_t trom[MT_TANEX_ROM_SIZE];
    for (int i = 0; i < MT_TANEX_ROM_SIZE; i++) trom[i] = (uint8_t)(i * 3 + 1);
    setup();
    CHECK(mt_read(&m, 0xC000) == 0xFF && mt_read(&m, 0xBFC0) == 0xFF);   /* sans TANEX : bus ouvert */
    mt_enable_tanex(&m, trom);
    CHECK(m.ram_size == MT_TANEX_RAM_END);
    mt_write(&m, 0x1FFF, 0x42);
    CHECK(mt_read(&m, 0x1FFF) == 0x42);                 /* RAM de TANEX */
    CHECK(mt_read(&m, 0x2000) == 0xFF);
    CHECK(mt_read(&m, 0xC000) == trom[0]);
    CHECK(mt_read(&m, 0xF7FF) == trom[MT_TANEX_ROM_SIZE - 1]);
    mt_write(&m, 0xC000, 0x00);
    CHECK(mt_read(&m, 0xC000) == trom[0]);              /* ROM protégée */
    CHECK(mt_read(&m, 0xF800) == rom[0]);               /* TANBUG toujours en $F800 */
    CHECK(mt_read(&m, 0xBFCE) == 0x80);                 /* IER de la VIA n° 1 */
    CHECK(mt_read(&m, 0xBFD1) == 0x60);                 /* statut ACIA */
    CHECK(mt_read(&m, 0xBFD5) == 0x60);                 /* répétée */
    CHECK(mt_read(&m, 0xBFC1) == 0xFF);                 /* joystick au repos */
    /* Timer 1 de la VIA n° 1 -> IRQ du 6502 */
    mt_write(&m, 0xBFCE, 0xC0);
    mt_write(&m, 0xBFC4, 5);
    mt_write(&m, 0xBFC5, 0);
    CHECK(!mt_irq(&m));
    (void)mt_tick(&m, 5);
    CHECK(!mt_irq(&m));
    int at = 5;                                         /* N + 1 à N + 3 : calage fin vérifié par le golden MAME */
    while (!mt_irq(&m) && at < 12) { (void)mt_tick(&m, 1); at++; }
    CHECK(mt_irq(&m) && at >= 6 && at <= 8);
    (void)mt_read(&m, 0xBFC4);
    CHECK(!mt_irq(&m));
    /* VIA n° 2 indépendante */
    mt_write(&m, 0xBFE3, 0xFF);
    CHECK(mt_read(&m, 0xBFE3) == 0xFF && mt_read(&m, 0xBFC3) == 0x00);
    mt_write(&m, 0xBFD2, 0x0B);
    CHECK(mt_peek(&m, 0xBFD2) == 0x0B);
    mt_reset(&m);
    CHECK(mt_read(&m, 0xBFE3) == 0x00 && mt_peek(&m, 0xBFD2) == 0x00);
    CHECK(mt_read(&m, 0x1FFF) == 0x42);                 /* RAM conservée */
}

static void test_boot_stub(void)
{
    static uint8_t code[MT_BOOT_LEN];
    setup();
    mt_write(&m, 0x01F0, 0x5A);                          /* octet de pile que PHA écrasera */
    mt_cpu_regs r = { .pc = 0x0234, .p = 0x01, .a = 0x11, .x = 0x22, .y = 0x33, .s = 0xF0 };
    mt_snapshot_arm_boot(&m, &r, code);
    /* Reset d'un vrai W65C02 : il relit d'abord l'adresse où il se trouvait (ici PC lui-même : Othello et
     * Lunar Lander reprennent dans la boucle clavier de TANBUG, $FE05), puis la pile, avant le vecteur. */
    (void)mt_read(&m, 0x0234); (void)mt_read(&m, 0x0234);
    (void)mt_read(&m, 0x0100); (void)mt_read(&m, 0x01FF); (void)mt_read(&m, 0x01FE);
    CHECK(mt_peek(&m, 0xBF00) == 0xA2);                  /* amorce toujours armée */
    CHECK(mt_peek(&m, 0xFFFC) == 0x00 && mt_peek(&m, 0xFFFD) == 0xBF);   /* vecteur détourné */
    CHECK(mt_peek(&m, 0xBF00) == 0xA2 && mt_peek(&m, 0xBF01) == 0xF0);   /* LDX #S */
    CHECK(mt_peek(&m, 0xBF04) == 0x31);                                  /* P | B | E */
    CHECK(mt_peek(&m, 0xBF0E) == 0x34 && mt_peek(&m, 0xBF0F) == 0x02);   /* JMP $0234 */
    CHECK(mt_read(&m, 0xFFFC) == 0x00);
    CHECK(mt_read(&m, 0xFFFD) == 0xBF);                  /* octet fort servi avant désarmement */
    CHECK(mt_peek(&m, 0xFFFC) == rom[0x7FC]);            /* vecteur servi une seule fois */
    CHECK(mt_peek(&m, 0xBF00) == 0xA2);                  /* amorce toujours là */
    mt_write(&m, 0x01F0, 0x31);                          /* PHA de l'amorce */
    (void)mt_read(&m, 0x0234);
    CHECK(mt_peek(&m, 0xBF00) == 0xA2);                  /* PC lu avant le JMP de l'amorce : toujours active */
    for (uint16_t a = MT_BOOT_BASE; a < MT_BOOT_BASE + 16; a++) (void)mt_read(&m, a);   /* jusqu'à JMP PC */
    (void)mt_read(&m, 0x0233);
    CHECK(mt_peek(&m, 0xBF00) == 0xA2);                  /* $0233 n'est pas PC : amorce active */
    (void)mt_read(&m, 0x0234);                           /* le 6502 atteint PC */
    CHECK(mt_peek(&m, 0xBF00) == 0xFF);                  /* amorce retirée (bus ouvert) */
    CHECK(mt_peek(&m, 0x01F0) == 0x5A);                  /* octet de pile restauré */
    mt_snapshot_arm_boot(&m, &r, code);
    mt_reset(&m);
    CHECK(mt_peek(&m, 0xFFFC) == rom[0x7FC]);            /* un reset désarme l'amorce */
}

static int samples, distinct;
static uint8_t last_sample;
static void count_sample(uint8_t s, void *u) { (void)u; if (samples++ == 0 || s != last_sample) distinct++; last_sample = s; }

static void test_sound(void)
{
    setup();
    CHECK(mt_read(&m, 0xBC01) == 0xFF);                  /* sans carte son : bus ouvert */
    mt_enable_sound(&m, 22050u * 256u, count_sample, NULL);
    mt_write(&m, 0xBC00, 8);                             /* AY n° 1, volume A = 15 */
    mt_write(&m, 0xBC01, 15);
    CHECK(mt_read(&m, 0xBC01) == 15);                    /* relu par $BC01 */
    CHECK(mt_read(&m, 0xBC00) == 0xFF);                  /* registre d'adresse : non lisible */
    mt_write(&m, 0xBC02, 8);                             /* AY n° 2 indépendant */
    CHECK(mt_read(&m, 0xBC03) == 0);
    mt_write(&m, 0xBC00, 7); mt_write(&m, 0xBC01, 0x3F);  /* tout coupé (au reset, R7 = 0 active tout) */
    samples = distinct = 0;
    (void)mt_tick(&m, 750000);                           /* 1 s : niveau constant */
    CHECK(samples == 22050);                             /* horloge d'échantillons exacte */
    int silent = distinct;
    mt_write(&m, 0xBC00, 0); mt_write(&m, 0xBC01, 0x40);  /* période A = $040 : 750 000 / 16 / 64 ≈ 732 Hz */
    mt_write(&m, 0xBC00, 7); mt_write(&m, 0xBC01, 0x3E);  /* tonalité A seule */
    samples = distinct = 0;
    (void)mt_tick(&m, 750000);
    CHECK(samples == 22050);
    CHECK(distinct > 1000 && silent <= 2);               /* le signal bascule (~1464 fronts par seconde) */
    mt_reset(&m);
    CHECK(mt_read(&m, 0xBC01) == 0);                     /* reset des AY */
}

static void test_colour_vdu(void)
{
    setup();
    mt_init(&m, rom, charset, 0xBC00);                  /* RAM système jusqu'à $BBFF */
    mt_write(&m, 0xA000, 0x11);
    CHECK(mt_read(&m, 0xA000) == 0x11);                 /* sans carte : RAM système */
    mt_enable_colour_vdu(&m);
    CHECK(mt_read(&m, 0xA000) == 0x00);                 /* RAM vidéo prioritaire (inhibe la RAM) */
    mt_write(&m, 0xA000, 0x41);
    mt_write(&m, 0xA7EF, 0x42);
    CHECK(mt_read(&m, 0xA000) == 0x41 && mt_read(&m, 0xA7EF) == 0x42);
    CHECK(m.mem[0xA000] == 0x11);                       /* RAM système intacte */
    CHECK(mt_read(&m, 0xA7F0) == 0x00);                 /* statut du MC6845 */
    mt_write(&m, 0xA7F0, 14); mt_write(&m, 0xA7F1, 0xFF);   /* curseur haut : masque $3F */
    mt_write(&m, 0xA7F0, 15); mt_write(&m, 0xA7F1, 0x34);
    CHECK(mv_cursor(&m.cvdu) == 0x3F34);
    mt_write(&m, 0xA7F0, 14);
    CHECK(mt_read(&m, 0xA7F1) == 0x3F);                 /* R14 se relit */
    mt_write(&m, 0xA7F0, 12); mt_write(&m, 0xA7F1, 0x02);
    mt_write(&m, 0xA7F0, 13); mt_write(&m, 0xA7F1, 0x80);
    CHECK(mv_start(&m.cvdu) == 0x0280);
    CHECK(mt_read(&m, 0xA7F1) == 0x00);                 /* R13 non relisible sur un MC6845 */
    mt_write(&m, 0xA7F2, 6); mt_write(&m, 0xA7F3, 0xFF); /* répété modulo 2 ; R6 masqué à $7F */
    CHECK(m.cvdu.reg[6] == 0x7F);
    CHECK(m.cvdu.ram[0x7F3] == 0xFF);                   /* l'écriture va aussi en RAM vidéo */
    CHECK(mt_read(&m, 0xA800) == m.mem[0xA800]);        /* hors de la carte */
}

/* Avec les vraies ROMs : vecteurs de TANBUG V3B (NMI et IRQ passent par la page zéro). */
/* ---- TANDOS ---- */

static tandos td;
static uint8_t td_rom[TD_ROM_SIZE];
static uint8_t disk[80 * 10 * 256];

static uint8_t disk_byte(int t, int s, int i) { return (uint8_t)(t * 7 + s * 13 + i); }

static void tandos_setup(bool with_disk, bool wp)
{
    for (int i = 0; i < TD_ROM_SIZE; i++) td_rom[i] = (uint8_t)(i * 3 + (i >> 8));
    for (int t = 0; t < 80; t++)
        for (int s = 0; s < 10; s++)
            for (int i = 0; i < 256; i++) disk[(t * 10 + s) * 256 + i] = disk_byte(t, s + 1, i);
    mt_init(&m, rom, charset, 0xBC00);
    mt_enable_tandos(&m, &td, td_rom);
    if (with_disk) CHECK(td_insert_mem(&td, 0, disk, sizeof disk, 0, wp));
}

/* Attend INTRQ ($BF94 bit 0) ou DRQ (bit 7), au plus `max` cycles ; renvoie l'état de la carte. */
static uint8_t td_wait(uint8_t mask, long max)
{
    for (long c = 0; c < max; c++) {
        uint8_t st = mt_read(&m, 0xBF94);
        if (st & mask) return st;
        mt_tick(&m, 1);
    }
    return 0;
}

static void td_cmd(uint8_t cmd)
{
    mt_write(&m, 0xBF90, cmd);
    mt_tick(&m, 1);
}

static void test_tandos_map(void)
{
    tandos_setup(false, false);
    CHECK(mt_read(&m, 0xB000) == td_rom[0x000]);      /* TANDOS : moitié basse de l'EPROM */
    CHECK(mt_read(&m, 0xB7FF) == td_rom[0x7FF]);
    CHECK(mt_read(&m, 0xA800) == td_rom[0x800]);      /* DBASIC : moitié haute (A12 ignorée) */
    CHECK(mt_read(&m, 0xAFFF) == td_rom[0xFFF]);
    mt_write(&m, 0xB000, (uint8_t)~td_rom[0]);
    CHECK(mt_read(&m, 0xB000) == td_rom[0]);           /* ROM */
    CHECK(m.mem[0xB000] == 0);                         /* RAM système inhibée */
    mt_write(&m, 0xB800, 0x5A);
    mt_write(&m, 0xBBFF, 0xA5);
    CHECK(mt_read(&m, 0xB800) == 0x5A && mt_read(&m, 0xBBFF) == 0xA5);
    CHECK(m.mem[0xB800] == 0);
    mt_write(&m, 0xA7FF, 0x11);                        /* sous la carte : RAM système */
    CHECK(mt_read(&m, 0xA7FF) == 0x11);
    CHECK(mt_read(&m, 0xBF95) == 0xFF && mt_read(&m, 0xBF97) == 0xFF);
    CHECK(mt_read(&m, 0xBF98) == 0xFF && mt_read(&m, 0xBF9F) == 0xFF);   /* GPIB absent */
    mt_write(&m, 0xBF91, 0x27);
    mt_write(&m, 0xBF92, 0x05);
    CHECK(mt_read(&m, 0xBF91) == 0x27 && mt_read(&m, 0xBF92) == 0x05);
    CHECK(mt_peek(&m, 0xBF91) == 0x27);
    m.disk = NULL;                                     /* sans la carte : bus ouvert en $BF90 */
    CHECK(mt_read(&m, 0xBF91) == 0xFF);
}

static void test_tandos_control(void)
{
    tandos_setup(false, false);
    CHECK(mt_read(&m, 0xBF94) == 0x00);
    mt_write(&m, 0xBF94, 0xFF);
    CHECK((mt_read(&m, 0xBF94) & 0x3E) == 0x3E);       /* bits 5-1 relus */
    CHECK(td.fdc.drive == 3 && td.fdc.side == 1);
    mt_write(&m, 0xBF96, 0x08);                        /* miroir en $BF96 : lecteur 2, face 0 */
    CHECK(td.fdc.drive == 2 && td.fdc.side == 0);
    CHECK(mt_read(&m, 0xBF96) == mt_read(&m, 0xBF94));
    mt_reset(&m);
    CHECK(td.control == 0 && td.fdc.drive == 0);
}

static void test_tandos_no_disk(void)
{
    tandos_setup(false, false);
    td_cmd(0x80);                                      /* lecture sans disquette : fin immédiate */
    CHECK(td_wait(0x01, 100) & 0x01);
    CHECK(!mt_irq(&m));                                /* IRQ non permise (bit 0 du contrôle) */
    mt_write(&m, 0xBF94, 0x01);
    CHECK(mt_irq(&m));
    CHECK(mt_read(&m, 0xBF90) & 0x80);                 /* NOT READY ; la lecture acquitte INTRQ */
    CHECK(!mt_irq(&m));
    CHECK(!td_insert_mem(&td, 1, disk, 1000, 0, false));      /* géométrie inconnue */
    CHECK(td_insert_mem(&td, 1, disk, 35 * 9 * 256, 0, false));
    CHECK(td_unit(&td, 1)->spt == 9 && td_unit(&td, 1)->tracks == 35);
    CHECK(td_insert_mem(&td, 1, disk, 40 * 9 * 256, 0, false));   /* ambigu : lu comme 36 x 10 (geo255) */
    CHECK(td_unit(&td, 1)->spt == 10 && td_unit(&td, 1)->tracks == 36);
    CHECK(!td_insert_mem(&td, 1, disk, 34 * 10 * 256, 0, false));
    CHECK(td_insert_mem(&td, 1, disk, 80 * 9 * 256, 0, false) && td_unit(&td, 1)->spt == 10);   /* 72 x 10 */
    CHECK(td_insert_mem(&td, 1, disk, 80 * 9 * 256, 9, false) && td_unit(&td, 1)->tracks == 80);
    CHECK(!td_insert_mem(&td, 1, disk, 35 * 9 * 256, 10, false));
    CHECK(td_insert_mem(&td, 1, disk, sizeof disk, 0, false) && td_unit(&td, 1)->tracks == 80);
}

static void test_tandos_read_write(void)
{
    tandos_setup(true, false);
    td_cmd(0x08);                                      /* RESTORE, tête chargée (h) */
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(td.hld && (mt_read(&m, 0xBF94) & 0x40));
    CHECK(mt_read(&m, 0xBF90) & 0x04);                 /* piste 0 */
    mt_write(&m, 0xBF93, 5);
    td_cmd(0x1C);                                      /* SEEK piste 5 avec vérification */
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK((mt_read(&m, 0xBF90) & 0x10) == 0 && mt_read(&m, 0xBF91) == 5);

    mt_write(&m, 0xBF92, 3);
    td_cmd(0x80);                                      /* READ SECTOR 5/3, attente active sur $BF94 bit 7 */
    int ok = 0;
    for (int i = 0; i < 256; i++) {
        if (!(td_wait(0x80, 1000) & 0x80)) break;
        ok += mt_read(&m, 0xBF93) == disk_byte(5, 3, i);
    }
    CHECK(ok == 256);
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) == 0x00);

    mt_write(&m, 0xBF92, 10);
    td_cmd(0xA0);                                      /* WRITE SECTOR 5/10 */
    int n = 0;
    for (int i = 0; i < 256; i++) {
        if (!(td_wait(0x80, 1000) & 0x80)) break;
        mt_write(&m, 0xBF93, (uint8_t)(0xFF - i));
        n++;
    }
    CHECK(n == 256);
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) == 0x00);
    CHECK(td_unit(&td, 0)->modified);
    CHECK(disk[(5 * 10 + 9) * 256] == 0xFF && disk[(5 * 10 + 9) * 256 + 255] == 0x00);
    CHECK(disk[(5 * 10 + 8) * 256] == disk_byte(5, 9, 0));   /* secteur voisin intact */

    mt_write(&m, 0xBF92, 11);
    td_cmd(0x80);                                      /* secteur 11 absent : RECORD NOT FOUND */
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) & 0x10);

    /* Piste 82, au-delà de l'image de 80 pistes : formatée et vide (FORMAT de TANDOS écrit la piste 80). */
    mt_write(&m, 0xBF93, 82);
    td_cmd(0x18);
    CHECK(td_wait(0x01, 1000) & 0x01);
    mt_write(&m, 0xBF92, 1);
    td_cmd(0x80);
    int z = 0;
    for (int i = 0; i < 256; i++) {
        if (!(td_wait(0x80, 1000) & 0x80)) break;
        z += mt_read(&m, 0xBF93) == 0;
    }
    CHECK(z == 256);
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) == 0x00);
    mt_write(&m, 0xBF94, 0x10);                        /* face 1 (unité 1) absente : lecteur non prêt */
    td_cmd(0x80);
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) & 0x80);
    mt_write(&m, 0xBF94, 0x00);

    /* Tête déchargée après 15 tours sans commande (MAME wd_fdc, hld_timeout du WD1793). */
    CHECK(td.hld);
    mt_tick(&m, TD_HLD_CYCLES - 10);
    CHECK(td.hld);
    mt_tick(&m, 20);
    CHECK(!td.hld && !(mt_read(&m, 0xBF94) & 0x40));
    td_cmd(0x00);                                      /* RESTORE sans h : tête non chargée */
    CHECK(!td.hld);
}

static void test_tandos_write_protect_and_format(void)
{
    tandos_setup(true, true);
    td_cmd(0xA0);
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) & 0x40);                 /* protégée en écriture */
    CHECK(!td_unit(&td, 0)->modified);

    /* WRITE TRACK (formatage) de la piste 2 : 10 secteurs remplis de $E5, rangés dans l'image. */
    tandos_setup(true, false);
    mt_write(&m, 0xBF93, 2);
    td_cmd(0x18);
    CHECK(td_wait(0x01, 1000) & 0x01);
    uint8_t fmt[4000];
    int k = 0;
    for (int s = 1; s <= 10; s++) {
        for (int i = 0; i < 12; i++) fmt[k++] = 0x00;
        for (int i = 0; i < 3; i++) fmt[k++] = 0xF5;
        fmt[k++] = 0xFE; fmt[k++] = 2; fmt[k++] = 0; fmt[k++] = (uint8_t)s; fmt[k++] = 1; fmt[k++] = 0xF7;
        for (int i = 0; i < 22; i++) fmt[k++] = 0x4E;
        for (int i = 0; i < 12; i++) fmt[k++] = 0x00;
        for (int i = 0; i < 3; i++) fmt[k++] = 0xF5;
        fmt[k++] = 0xFB;
        for (int i = 0; i < 256; i++) fmt[k++] = 0xE5;
        fmt[k++] = 0xF7;
        for (int i = 0; i < 24; i++) fmt[k++] = 0x4E;
    }
    td_cmd(0xF0);
    int i = 0;
    for (;;) {
        uint8_t st = td_wait(0x81, 1000);
        if (!st || (st & 0x01)) break;
        mt_write(&m, 0xBF93, i < k ? fmt[i] : 0x4E);
        i++;
    }
    CHECK(i > k);
    CHECK((mt_read(&m, 0xBF90) & 0x5C) == 0);
    int e5 = 0;
    for (int j = 0; j < 10 * 256; j++) e5 += disk[2 * 10 * 256 + j] == 0xE5;
    CHECK(e5 == 10 * 256);
    CHECK(disk[3 * 10 * 256] == disk_byte(3, 1, 0));   /* piste suivante intacte */
    mt_write(&m, 0xBF92, 7);
    td_cmd(0x80);                                      /* relecture du secteur formaté */
    int ok = 0;
    for (int j = 0; j < 256; j++) {
        if (!(td_wait(0x80, 1000) & 0x80)) break;
        ok += mt_read(&m, 0xBF93) == 0xE5;
    }
    CHECK(ok == 256);
}

/* Image en flux : lectures par piste entière, écriture par secteur, échec de lecture -> RECORD NOT FOUND. */
static int stream_reads, stream_writes;
static bool stream_fail;
static bool stream_read(void *ctx, uint32_t off, uint8_t *buf, uint32_t len)
{
    (void)ctx;
    stream_reads++;
    if (stream_fail) return false;
    memcpy(buf, disk + off, len);
    return true;
}
static bool stream_write(void *ctx, uint32_t off, const uint8_t *buf, uint32_t len)
{
    (void)ctx;
    stream_writes++;
    CHECK(len == 256 && off % 256 == 0);
    memcpy(disk + off, buf, len);
    return true;
}

static void test_tandos_stream(void)
{
    tandos_setup(false, false);
    stream_reads = stream_writes = 0;
    stream_fail = false;
    CHECK(td_insert(&td, 0, sizeof disk, 0, stream_read, stream_write, NULL));
    mt_write(&m, 0xBF93, 7);
    td_cmd(0x18);
    CHECK(td_wait(0x01, 1000) & 0x01);
    mt_write(&m, 0xBF92, 2);
    td_cmd(0xA0);
    for (int i = 0; i < 256; i++) {
        if (!(td_wait(0x80, 1000) & 0x80)) break;
        mt_write(&m, 0xBF93, 0x42);
    }
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(stream_writes == 1 && disk[(7 * 10 + 1) * 256] == 0x42 && disk[(7 * 10 + 1) * 256 + 255] == 0x42);
    CHECK(stream_reads == 1);                          /* une lecture pour la piste 7 */
    stream_fail = true;
    mt_write(&m, 0xBF93, 9);
    td_cmd(0x18);
    CHECK(td_wait(0x01, 1000) & 0x01);
    td_cmd(0x80);
    CHECK(td_wait(0x01, 1000) & 0x01);
    CHECK(mt_read(&m, 0xBF90) & 0x10);                 /* piste illisible */
    CHECK(td_unit(&td, 0)->failed);
    CHECK(!td_insert(&td, 0, sizeof disk, 0, NULL, NULL, NULL));
}

/* ---- Cassette ---- */

static int16_t tape_samples[100];
static int tape_written, tape_last;
static bool tape_src(void *ctx, uint32_t i, int16_t *s)
{
    (void)ctx;
    if (i >= 100) return false;
    *s = tape_samples[i];
    return true;
}
static void tape_sink(void *ctx, int16_t s) { (void)ctx; tape_written++; tape_last = s; }

static const char *hex_text;

static bool hex_src(void *ctx, uint32_t off, uint8_t *buf, uint32_t len)
{
    (void)ctx;
    memcpy(buf, hex_text + off, len);
    return true;
}

static bool hex_fail(void *ctx, uint32_t off, uint8_t *buf, uint32_t len)
{
    (void)ctx; (void)off; (void)buf; (void)len;
    return false;
}

static hex_status hex_try(const char *text, hex_info *info)
{
    setup();
    hex_text = text;
    return hex_load_stream(&m, hex_src, NULL, (uint32_t)strlen(text), info);
}

static void test_hexfile(void)
{
    hex_info hi;
    /* Texte libre ignoré, CRLF, commentaire après tabulation, correctif appliqué ensuite, correctif désactivé. */
    CHECK(hex_try("Titre\r\nG44 to start\r\n0044 FF hors bloc\r\n{\r\n0044 A2 00\t\tstart:\tldx #00\r\n\r\n"
                  "0046 8A\r\n// note\r\n}\r\npatch\r\n{\r\n0045 07\r\n}\r\n//{\r\n//0046 EA\r\n//}\r\n", &hi) == HEX_OK);
    CHECK(m.mem[0x44] == 0xA2 && m.mem[0x45] == 0x07 && m.mem[0x46] == 0x8A);
    CHECK(hi.bytes == 4 && hi.first == 0x44 && hi.last == 0x46);
    /* Minuscules, espaces autour des accolades, dernière ligne sans fin de ligne, plus de 8 octets par ligne. */
    CHECK(hex_try(" { \n0100 01 02 03 04 05 06 07 08 09 0a\n}", &hi) == HEX_OK);
    CHECK(m.mem[0x100] == 1 && m.mem[0x109] == 10 && hi.bytes == 10);
    /* Long commentaire coupé : sans effet ; ligne coupée au milieu des octets : refusée. */
    static char big[600];
    snprintf(big, sizeof big, "{\n0040 11\t%0300d\n}\n", 0);
    CHECK(hex_try(big, &hi) == HEX_OK && m.mem[0x40] == 0x11);
    int n = snprintf(big, sizeof big, "{\n0040");
    for (int i = 0; i < 80; i++) n += snprintf(big + n, sizeof big - (size_t)n, " 22");
    snprintf(big + n, sizeof big - (size_t)n, "\n}\n");
    CHECK(hex_try(big, &hi) == HEX_ERR_SYNTAX && m.mem[0x40] == 0);
    /* Refus : rien n'est écrit, la ligne fautive est donnée. */
    CHECK(hex_try("{\n0040 11\n0041 GG\n}\n", &hi) == HEX_ERR_SYNTAX && hi.line == 3 && m.mem[0x40] == 0);
    CHECK(hex_try("{\n0040 11 jsr\n}\n", &hi) == HEX_ERR_SYNTAX && m.mem[0x40] == 0);
    CHECK(hex_try("{\n0040 11\n{\n}\n", &hi) == HEX_ERR_SYNTAX);
    CHECK(hex_try("}\n", &hi) == HEX_ERR_SYNTAX);
    CHECK(hex_try("{\n0040 11\n", &hi) == HEX_ERR_UNCLOSED && m.mem[0x40] == 0);
    CHECK(hex_try("rien\n{\n}\n", &hi) == HEX_ERR_EMPTY);
    CHECK(hex_try("", &hi) == HEX_ERR_EMPTY);
    CHECK(hex_try("{\n0040 11\n03FF 22 33\n}\n", &hi) == HEX_ERR_RAM && m.mem[0x40] == 0 && m.mem[0x3FF] == 0);
    CHECK(hex_try("{\nBFF0 00\n}\n", &hi) == HEX_ERR_RAM);
    setup();
    mt_enable_tanram(&m);
    hex_text = "{\n2000 5A\n}\n";
    CHECK(hex_load_stream(&m, hex_src, NULL, (uint32_t)strlen(hex_text), &hi) == HEX_OK && mt_peek(&m, 0x2000) == 0x5A);
    CHECK(hex_load_stream(&m, hex_fail, NULL, 10, &hi) == HEX_ERR_READ);
    CHECK(!strcmp(hex_status_text(HEX_ERR_RAM), "hors de la RAM"));
}

static void test_tape(void)
{
    mt_tape t;
    tp_init(&t);
    CHECK(tp_tick(&t, false) == true);                       /* rien inséré : CB2 haut, comme MAME */
    for (int i = 0; i < 100; i++) tape_samples[i] = i < 10 ? -10000 : i < 20 ? 1000 : i < 30 ? 10000 : -1000;
    tp_insert(&t, tape_src, NULL, 1000);                     /* 1 000 échantillons/s = 750 cycles chacun */
    CHECK(tp_tick(&t, false) == true && !t.playing);         /* à l'arrêt */
    tp_play(&t);
    bool lvl = true;
    int first_low = -1, back_high = -1;
    for (int c = 1; c <= 30000 && t.playing; c++) {
        lvl = tp_tick(&t, false);
        if (!lvl && first_low < 0) first_low = c;
        if (lvl && first_low >= 0 && back_high < 0) back_high = c;
    }
    CHECK(first_low == 38);                                  /* première lecture à 20 kHz : après 37,5 cycles */
    CHECK(back_high >= 20 * 750 && back_high < 20 * 750 + 38);   /* 1000 < seuil : niveau gardé jusqu'à 10000 */
    for (int c = 0; c < 80 * 750 && t.playing; c++) lvl = tp_tick(&t, false);
    CHECK(!t.playing && t.ended && lvl == true);              /* -1000 > -seuil : reste haut ; fin de bande */
    tp_record(&t, tape_sink, NULL, 44100);
    tape_written = 0;
    for (int c = 0; c < 750000; c++) tp_tick(&t, c & 1024);
    CHECK(tape_written == 44100);
    tp_tick(&t, true);
    for (int c = 0; c < 100; c++) tp_tick(&t, true);
    CHECK(tape_last == 32767);

    /* Machine : PB7 de la VIA n° 1 vers la bande, la bande vers CB2 (interruption sur front montant). */
    setup();
    mt_enable_tanex(&m, NULL);
    tp_init(&t);
    for (int i = 0; i < 100; i++) tape_samples[i] = (i & 1) ? 20000 : -20000;
    tp_insert(&t, tape_src, NULL, 1000);
    tp_play(&t);
    mt_attach_tape(&m, &t);
    mt_write(&m, 0xBFCC, 0x40);                              /* PCR : CB2 en entrée, front montant */
    mt_tick(&m, 700);                                        /* échantillon 0 : bas */
    CHECK(!m.via[0].cb2_in && !(m.via[0].ifr & VIA_INT_CB2));
    mt_tick(&m, 90);                                         /* échantillon 1 : haut, front montant */
    CHECK(m.via[0].cb2_in && (m.via[0].ifr & VIA_INT_CB2));
    tp_record(&t, tape_sink, NULL, 750000);
    mt_write(&m, 0xBFCB, 0xC0);                              /* ACR : T1 en roue libre, carré sur PB7 */
    mt_write(&m, 0xBFC4, 10);
    mt_write(&m, 0xBFC5, 0);
    int changes = 0, prev = 0;
    for (int c = 0; c < 120; c++) { mt_tick(&m, 1); if (tape_last != prev) { changes++; prev = tape_last; } }
    CHECK(changes >= 9 && changes <= 11);                    /* demi-période de 12 cycles (N + 2) */
}

/* Demi-vitesse : cassette enregistrée par un Microtan à 1,5 MHz. */
static void test_tape_half(void)
{
    mt_tape t;
    tp_init(&t);
    CHECK(!t.half);
    for (int i = 0; i < 100; i++) tape_samples[i] = i < 10 ? -10000 : 10000;
    tp_set_half(&t, true);
    tp_insert(&t, tape_src, NULL, 1000);                     /* le réglage survit à l'insertion */
    CHECK(t.half);
    tp_play(&t);
    int back_high = -1;
    bool seen_low = false;
    for (int c = 1; c <= 30000 && back_high < 0; c++) {
        bool lvl = tp_tick(&t, false);
        if (!lvl) seen_low = true;
        else if (seen_low) back_high = c;
    }
    CHECK(back_high >= 20 * 750 && back_high < 20 * 750 + 38);   /* échantillon 10 deux fois plus tard */
    /* Changement en cours de lecture : même point de la bande. */
    uint64_t at = t.play_cycles * t.read_rate / (TP_CLOCK_HZ * 2);
    tp_set_half(&t, false);
    CHECK(!t.half && t.play_cycles * t.read_rate / TP_CLOCK_HZ == at);
    tp_set_half(&t, false);                                  /* sans changement : rien ne bouge */
    CHECK(t.play_cycles * t.read_rate / TP_CLOCK_HZ == at);
    tp_set_half(&t, true);
    CHECK(t.play_cycles * t.read_rate / (TP_CLOCK_HZ * 2) == at);
    /* Fin de bande : 100 échantillons à 500 par seconde utile = 150 000 cycles. */
    int cycles = 0;
    tp_insert(&t, tape_src, NULL, 1000);
    tp_play(&t);
    while (t.playing && cycles < 400000) { tp_tick(&t, false); cycles++; }
    CHECK(t.ended && cycles >= 100 * 1500 && cycles < 100 * 1500 + 38);
}

/* Échantillon courant tenu sans division de 64 bits : toujours celui de la formule exacte. */
typedef struct { const mt_tape *t; long reads, wrong; } index_check;

static bool index_src(void *ctx, uint32_t index, int16_t *sample)
{
    index_check *c = ctx;
    c->reads++;
    if (index != (uint32_t)(c->t->play_cycles * c->t->read_rate / (TP_CLOCK_HZ << c->t->half))) c->wrong++;
    *sample = (index & 1) ? 20000 : -20000;
    return true;
}

static void test_tape_index(void)
{
    static const uint32_t rates[] = { 1, 1000, 8000, 11025, 22050, 44100, 48000, 96000, 192000, TP_RATE_MAX };
    mt_tape t;
    uint32_t seed = 1;
    for (unsigned r = 0; r < sizeof rates / sizeof rates[0]; r++) {
        index_check c = { &t, 0, 0 };
        tp_init(&t);
        tp_insert(&t, index_src, &c, rates[r]);
        tp_play(&t);
        for (int i = 0; i < 3000000; i++) {
            tp_tick(&t, false);
            seed = seed * 1103515245u + 12345u;
            if ((seed >> 16) % 200000 == 0) tp_set_half(&t, !t.half);   /* en cours de lecture */
        }
        CHECK(c.reads > 75000 && c.wrong == 0);
    }
    tp_init(&t);
    tp_insert(&t, tape_src, NULL, TP_RATE_MAX + 1);             /* fréquence inutilisable : pas de bande */
    tp_play(&t);
    CHECK(!t.read && !t.playing);
}

/* Chemin court de mt_read et mt_write : même résultat et même état que le chemin complet. */
static void fast_setup(mt_machine *x, int config, tandos *card)
{
    static uint8_t tanex_rom[MT_TANEX_ROM_SIZE], td_rom[TD_ROM_SIZE];
    for (int i = 0; i < MT_TANEX_ROM_SIZE; i++) tanex_rom[i] = (uint8_t)(i * 7);
    for (int i = 0; i < TD_ROM_SIZE; i++) td_rom[i] = (uint8_t)(i * 3);
    mt_init(x, rom, charset, 0x400);
    if (config >= 1) mt_enable_tanex(x, tanex_rom);
    if (config == 2 || config == 4) mt_enable_tanram(x);
    if (config >= 3) mt_enable_colour_vdu(x);
    if (config == 4) { mt_enable_sound(x, 0, NULL, NULL); mt_enable_tandos(x, card, td_rom); }
    if (config == 5) mt_init(x, rom, charset, 0x10000);          /* RAM jusqu'aux cartes */
    x->chunky = true;
}

static void test_fast_path(void)
{
    static mt_machine a, b;
    static tandos ca, cb;
    setup();                                                     /* remplit rom et charset */
    for (int config = 0; config <= 5; config++) {
        fast_setup(&a, config, &ca);
        fast_setup(&b, config, &cb);
        for (uint32_t addr = 0; addr < 0x10000; addr++) {
            uint8_t v = (uint8_t)(addr * 11 + (addr >> 8));
            mt_write(&a, (uint16_t)addr, v);
            mt_write_io(&b, (uint16_t)addr, v);
        }
        long wrong = 0;
        for (uint32_t addr = 0; addr < 0x10000; addr++)
            if (mt_read(&a, (uint16_t)addr) != mt_read_io(&b, (uint16_t)addr)) wrong++;
        CHECK(wrong == 0);
        CHECK(!memcmp(a.mem, b.mem, sizeof a.mem) && !memcmp(a.chunky_cell, b.chunky_cell, sizeof a.chunky_cell));
        CHECK(a.chunky == b.chunky && !memcmp(&a.cvdu, &b.cvdu, sizeof a.cvdu) &&
              !memcmp(a.rom, b.rom, sizeof a.rom) && !memcmp(a.tanex_rom, b.tanex_rom, sizeof a.tanex_rom));
        CHECK(config != 4 || !memcmp(ca.ram, cb.ram, sizeof ca.ram));
        CHECK(a.ram_fast <= MT_FAST_END && a.ram_fast <= (a.tanram ? MT_RAM_MAX : a.ram_size));
    }
    /* Amorce d'instantané : le chemin court s'efface (code servi à la place de la RAM, fin sur une lecture). */
    static uint8_t stub[MT_BOOT_LEN];
    const mt_cpu_regs regs = { .pc = 0x0300, .s = 0xF0 };
    fast_setup(&a, 1, &ca);
    mt_snapshot_arm_boot(&a, &regs, stub);
    CHECK(mt_read(&a, MT_BOOT_BASE) == 0xA2);                    /* LDX # de l'amorce */
    CHECK(mt_read(&a, 0xFFFC) == (MT_BOOT_BASE & 0xFF));
    (void)mt_read(&a, 0xFFFD);
    for (uint16_t x = MT_BOOT_BASE; x < MT_BOOT_BASE + 16; x++) (void)mt_read(&a, x);
    (void)mt_read(&a, 0x0300);                                   /* le 6502 atteint le jeu */
    CHECK(a.boot_code == NULL);
}

/* Carte son à échéances : mêmes échantillons, aux mêmes cycles, que le calcul cycle par cycle. */
static int ref_got, bd_got;
static uint8_t ref_value, bd_value;
static void bd_catch(uint8_t s, void *u) { (void)u; bd_got++; bd_value = s; }

static void test_sound_events(void)
{
    static const uint32_t rates[] = { 22050u * 256u, 5644801u, 44100u * 256u + 77u, 7500u * 256u, 750000u * 256u, 0 };
    static bulldog b, ref;
    uint32_t seed = 7;
    for (unsigned r = 0; r < sizeof rates / sizeof rates[0]; r++) {
        uint32_t rate = rates[r], acc = 0, ticks = 0;
        bd_init(&b, rate, bd_catch, NULL);
        bd_init(&ref, 0, NULL, NULL);                            /* puces de référence, avancées à la main */
        long wrong = 0, samples_seen = 0;
        for (int i = 0; i < 1500000; i++) {
            seed = seed * 1103515245u + 12345u;
            if ((seed >> 16) % 97 == 0) {
                uint16_t addr = (uint16_t)(0xBC00 + ((seed >> 8) & 3));
                uint8_t v = (uint8_t)((addr & 1) ? seed >> 3 : (seed >> 3) & 15);
                bd_write(&b, addr, v);
                bd_write(&ref, addr, v);
            }
            if (i == 700000) { bd_reset(&b); bd_reset(&ref); acc = ticks = 0; }
            bd_got = ref_got = 0;
            bd_tick(&b);
            ticks = (ticks + 1) & 127;
            if ((ticks & 63) == 0) {
                ay38910psg_tick_channels(&ref.ay[0]);
                ay38910psg_tick_channels(&ref.ay[1]);
                if (ticks == 0) {
                    ay38910psg_tick_envelope_generator(&ref.ay[0]);
                    ay38910psg_tick_envelope_generator(&ref.ay[1]);
                }
            }
            if (rate) {
                acc += rate;
                if (acc >= 256u * BD_CLOCK_HZ) { acc -= 256u * BD_CLOCK_HZ; ref_got = 1; ref_value = bd_sample(&ref); }
            }
            if (bd_got != ref_got || (ref_got && bd_value != ref_value)) wrong++;
            samples_seen += ref_got;
        }
        CHECK(wrong == 0);
        CHECK(!rate || samples_seen > 10000);
        CHECK(bd_sample(&b) == bd_sample(&ref));
    }
}

static void test_tanram(void)
{
    setup();
    mt_write(&m, 0x2000, 0x11);
    CHECK(mt_read(&m, 0x2000) == 0xFF);                       /* sans TANRAM : bus ouvert */
    mt_enable_tanram(&m);
    mt_write(&m, 0x2000, 0x11);
    mt_write(&m, 0xBBFF, 0x22);
    CHECK(mt_read(&m, 0x2000) == 0x11 && mt_read(&m, 0xBBFF) == 0x22);
    mt_write(&m, 0x1000, 0x33);
    CHECK(mt_read(&m, 0x1000) == 0xFF);                       /* $0400-$1FFF : TANEX, absente */
    mt_write(&m, 0xBC00, 0x44);
    CHECK(mt_read(&m, 0xBC00) == 0xFF);                       /* au-delà : E/S */
    mt_enable_colour_vdu(&m);
    mt_write(&m, 0xA000, 0x55);
    CHECK(m.mem[0xA000] != 0x55 && m.cvdu.ram[0] == 0x55);    /* la Colour VDU prime sur TANRAM */
}

/* .M65 : adresse de fin incluse (MAME) ou nombre d'octets (geo255, blibble.m65), version 1 (haute résolution). */
static void test_m65_conventions(void)
{
    static uint8_t f[4 + 0x3000 + 153 + 4 * 8192];
    size_t tail = 153;                                        /* VIA, VIA, E/S, $BC04, chunky, AY, AY, bits, CPU */
    for (int conv = 0; conv < 3; conv++) {
        size_t bytes = 0x3000;
        size_t field = conv == 0 ? 0x2FFF : 0x3000;           /* 0 : MAME (fin incluse), 1-2 : nombre (geo255) */
        size_t size = 4 + bytes + tail + (conv == 2 ? 4 * 8192 : 0);
        memset(f, 0, sizeof f);
        f[0] = conv == 2;                                     /* version 1 : 4 plans haute résolution à la fin */
        f[2] = (uint8_t)field; f[3] = (uint8_t)(field >> 8);
        f[4 + 0x2ABC] = 0x5A;
        uint8_t *r = f + 4 + bytes + 48 + 1 + 1 + 32 + 64;      /* registres */
        r[0] = 0x34; r[1] = 0x12; r[2] = 0x04; r[3] = 0xAA; r[6] = 0xF0;
        CHECK(mt_m65_expected_size(f, size) == size);
        CHECK(mt_m65_ram_bytes(f, size) == bytes);
        CHECK(mt_m65_expected_size(f, size - 2) == 0);      /* size - 1 : valide selon l autre convention */
        setup();
        mt_enable_tanex(&m, NULL);
        mt_enable_tanram(&m);
        mt_cpu_regs regs;
        CHECK(mt_snapshot_load(&m, f, size, &regs) == 0);
        CHECK(mt_read(&m, 0x2ABC) == 0x5A && regs.pc == 0x1234 && regs.a == 0xAA && regs.s == 0xF0);
    }
}

static void test_real_rom(void)
{
    uint8_t r[MT_ROM_SIZE], c[MT_CHARSET_SIZE];
    FILE *fr = fopen("roms/mt65/tanbug3b.k3", "rb");
    FILE *fc = fopen("roms/mt65/charset.rom", "rb");
    if (!fr || !fc) {
        printf("SKIP  test_real_rom (roms/mt65 absent)\n");
        if (fr) fclose(fr);
        if (fc) fclose(fc);
        return;
    }
    CHECK(fread(r, 1, sizeof r, fr) == sizeof r);
    CHECK(fread(c, 1, sizeof c, fc) == sizeof c);
    fclose(fr);
    fclose(fc);
    mt_init(&m, r, c, 0x400);
    CHECK(mt_read(&m, 0xFFFA) == 0x07 && mt_read(&m, 0xFFFB) == 0x00);   /* NMI   -> $0007 */
    CHECK(mt_read(&m, 0xFFFC) == 0x00 && mt_read(&m, 0xFFFD) == 0xFC);   /* RESET -> $FC00 */
    CHECK(mt_read(&m, 0xFFFE) == 0x04 && mt_read(&m, 0xFFFF) == 0x00);   /* IRQ   -> $0004 */
}

int main(void)
{
    test_ram();
    test_ram_size();
    test_rom();
    test_chunky();
    test_keyboard();
    test_nmi();
    test_keypad_and_unused();
    test_peek_no_side_effect();
    test_reset();
    test_render();
    test_render_line();
    test_tanex();
    test_boot_stub();
    test_sound();
    test_colour_vdu();
    test_tandos_map();
    test_tandos_control();
    test_tandos_no_disk();
    test_tandos_read_write();
    test_tandos_write_protect_and_format();
    test_tandos_stream();
    test_hexfile();
    test_tape();
    test_tape_half();
    test_tape_index();
    test_fast_path();
    test_sound_events();
    test_tanram();
    test_m65_conventions();
    test_real_rom();
    printf("---- core : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
