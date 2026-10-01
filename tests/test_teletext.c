/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests du rendu Télétexte (src/teletext.c), d'après le SAA5050 de MAME. */
#include "../src/teletext.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, passes;
#define CHECK(cond) do { if (cond) passes++; else { failures++; printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static mpvdu v;
static bool bottom[TT_ROWS];
static uint8_t line[TT_W];

static void put(int row, int col, const uint8_t *codes, int n)
{
    for (int i = 0; i < n; i++) v.ram[row * TT_COLS + col + i] = codes[i];
}

static void render(int y, unsigned frame)
{
    tt_frame_rows(&v, bottom);
    tt_render_line(&v, bottom, y, frame, line);
}

static int count(int x0, int x1, uint8_t colour)
{
    int n = 0;
    for (int x = x0; x < x1; x++) n += line[x] == colour;
    return n;
}

int main(void)
{
    tt_init();
    mv_init(&v);
    memset(v.ram, ' ', sizeof v.ram);
    v.reg[10] = 0x20;                                        /* curseur absent */

    /* 'A' blanc sur noir (début de rangée : blanc, fond noir, alphanumérique). */
    put(0, 0, (const uint8_t *)"A", 1);
    render(4, 0);                                            /* ligne 2 du glyphe */
    CHECK(count(0, 12, 7) > 0 && count(0, 12, 7) + count(0, 12, 0) == 12);
    CHECK(line[0] == 0 && line[1] == 0);                     /* 2 pixels de marge à gauche */
    render(18, 0);                                           /* 10e ligne de la ROM : vide */
    CHECK(count(0, 12, 0) == 12);

    /* Code couleur : la case de contrôle est un espace, la couleur vaut pour la suite (set-after). */
    uint8_t red_a[] = { 0x01, 'A' };
    put(1, 0, red_a, 2);
    render(20 + 4, 0);
    CHECK(count(0, 12, 0) == 12);                            /* case de contrôle vide */
    CHECK(count(12, 24, 1) > 0 && count(12, 24, 7) == 0);    /* 'A' en rouge */

    /* Mosaïque blanche pleine, contiguë puis séparée. */
    uint8_t gfx[] = { 0x17, 0x7F, 0x1A, 0x7F };
    put(2, 0, gfx, 4);
    render(40 + 1, 0);
    CHECK(count(12, 24, 7) == 12);                           /* bloc plein */
    CHECK(count(36, 48, 7) == 8);                            /* séparé : masque $3CF, 8 pixels sur 12 */
    render(40 + 5, 0);                                       /* ligne 5 : bande séparatrice */
    CHECK(count(36, 48, 7) == 0 && count(12, 24, 7) == 12);

    /* Nouveau fond : 0x1D prend la couleur courante comme fond, tout de suite. */
    uint8_t bgline[] = { 0x04, 0x1D, ' ', 0x1C, ' ' };
    put(3, 0, bgline, 5);
    render(60 + 4, 0);
    CHECK(count(12, 24, 4) == 12 && count(24, 36, 4) == 12); /* fond bleu dès la case 0x1D */
    CHECK(count(36, 48, 0) == 12);                           /* 0x1C : fond noir */

    /* Maintien graphique : la case de contrôle reprend la dernière mosaïque. */
    uint8_t hold[] = { 0x11, 0x7F, 0x1E, 0x02 };
    put(4, 0, hold, 4);
    render(80 + 1, 0);
    CHECK(count(24, 36, 1) == 12);                           /* 0x1E : la case de contrôle reprend la mosaïque (rouge) */
    CHECK(count(36, 48, 1) == 12);                           /* 0x02 : encore la mosaïque, couleur précédente (set-after) */

    /* Double hauteur : rangée 6 (haut), rangée 7 (bas, données de la rangée 6). */
    uint8_t dh[] = { 0x0D, 'A' };
    put(6, 0, dh, 2);
    uint8_t junk[] = { 'Z', 'Z' };
    put(7, 0, junk, 2);
    tt_frame_rows(&v, bottom);
    CHECK(!bottom[6] && bottom[7] && !bottom[8]);
    render(120 + 10, 0);                                     /* haut : ligne 10 = 5e ligne du glyphe */
    uint8_t top[TT_W]; memcpy(top, line, TT_W);
    render(140 + 0, 0);                                      /* bas : 1re ligne = ligne 10 du haut */
    CHECK(memcmp(top + 12, line + 12, 12) == 0);             /* même moitié du 'A' : données reprises */
    CHECK(count(24, 36, 0) == 12);                           /* 'Z' de la rangée 7 non affiché */

    /* Bit 7 : couleurs inversées. */
    put(9, 0, (const uint8_t *)"\xA0", 1);
    render(180 + 4, 0);
    CHECK(count(0, 12, 7) == 12);                            /* espace inversé : blanc plein */

    /* Clignotement : le caractère disparaît quand (image & $30) == 0. */
    uint8_t fl[] = { 0x08, 'A' };
    put(10, 0, fl, 2);
    render(200 + 4, 0x00);
    CHECK(count(12, 24, 7) == 0);
    render(200 + 4, 0x10);
    CHECK(count(12, 24, 7) > 0);

    /* Adresse de début du MC6845 (R12-R13) : la rangée 0 affiche l'adresse $40. */
    v.reg[13] = 0x40;
    render(4, 0);
    CHECK(count(12, 24, 1) > 0);                             /* la rangée 1 ('A' rouge) monte en rangée 0 */
    v.reg[13] = 0;

    /* Curseur (R14-R15) fixe sur les lignes R10-R11 : case inversée. */
    v.reg[10] = 0x00; v.reg[11] = 9; v.reg[14] = (64 * 11 + 5) >> 8; v.reg[15] = (64 * 11 + 5) & 0xFF;
    render(220 + 4, 0);
    CHECK(count(60, 72, 7) == 12);
    v.reg[10] = 0x20;
    render(220 + 4, 0);
    CHECK(count(60, 72, 0) == 12);                           /* mode « pas de curseur » */
    v.reg[10] = 0x00;                                        /* curseur fixe pour la comparaison qui suit */

    /* Chemin du firmware : plans directs identiques à tt_render_line + placement centré dans 960, sur toutes
     * les lignes de l'écran de test (couleurs, mosaïques, double hauteur, inversion, curseur, clignotement). */
    {
        uint32_t r[30], g[30], b[30];
        int same = 1;
        for (unsigned frame = 0; frame < 64; frame += 16) {
            tt_frame_rows(&v, bottom);
            for (int y = 0; y < TT_H; y++) {
                tt_render_line(&v, bottom, y, frame, line);
                tt_render_planes(&v, bottom, y, frame, 960, r, g, b);
                for (int x = 0; x < 960; x++) {
                    int lx = x - (960 - TT_W) / 2;
                    uint8_t want = (lx >= 0 && lx < TT_W) ? line[lx] : 0;
                    uint8_t got = (uint8_t)(((r[x >> 5] >> (x & 31)) & 1) | (((g[x >> 5] >> (x & 31)) & 1) << 1) |
                                            (((b[x >> 5] >> (x & 31)) & 1) << 2));
                    if (got != want) same = 0;
                }
            }
        }
        CHECK(same);
    }

    printf("---- teletext : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
