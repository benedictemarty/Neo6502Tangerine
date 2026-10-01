/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests unitaires du cœur Microtan (src/microtan.c). */
#include "../src/microtan.h"
#include "../src/snapshot.h"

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
    (void)mt_tick(&m, 7);
    CHECK(!mt_irq(&m));
    (void)mt_tick(&m, 1);
    CHECK(mt_irq(&m));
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
    CHECK(mt_peek(&m, 0xFFFC) == 0x00 && mt_peek(&m, 0xFFFD) == 0xBF);   /* vecteur détourné */
    CHECK(mt_peek(&m, 0xBF00) == 0xA2 && mt_peek(&m, 0xBF01) == 0xF0);   /* LDX #S */
    CHECK(mt_peek(&m, 0xBF04) == 0x31);                                  /* P | B | E */
    CHECK(mt_peek(&m, 0xBF0E) == 0x34 && mt_peek(&m, 0xBF0F) == 0x02);   /* JMP $0234 */
    CHECK(mt_read(&m, 0xFFFC) == 0x00);
    CHECK(mt_read(&m, 0xFFFD) == 0xBF);                  /* octet fort servi avant désarmement */
    CHECK(mt_peek(&m, 0xFFFC) == rom[0x7FC]);            /* vecteur servi une seule fois */
    CHECK(mt_peek(&m, 0xBF00) == 0xA2);                  /* amorce toujours là */
    mt_write(&m, 0x01F0, 0x31);                          /* PHA de l'amorce */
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
    test_real_rom();
    printf("---- core : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
