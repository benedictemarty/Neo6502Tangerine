/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests de la mise à l'échelle DVI (src/scale.c), comparée à un calcul pixel par pixel. */
#include "../src/scale.h"

#include <stdio.h>
#include <stdlib.h>

static int failures, passes;
#define CHECK(cond) do { if (cond) passes++; else { failures++; printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static int pixel(const uint32_t *w, int x) { return (w[x >> 5] >> (x & 31)) & 1; }

static int check_line(const uint32_t *table, const uint8_t *bytes, int width)
{
    uint32_t words[64];
    for (int i = 0; i < 64; i++) words[i] = 0xDEADBEEF;         /* tout doit être réécrit */
    sc_line(table, bytes, words, width);
    int left = (width - 256 * SC_SCALE_X) / 2;
    for (int x = 0; x < width; x++) {
        int expect = 0;
        if (x >= left && x < left + 256 * SC_SCALE_X) {
            int sx = (x - left) / SC_SCALE_X;
            expect = (bytes[sx >> 3] >> (7 - (sx & 7))) & 1;
        }
        if (pixel(words, x) != expect) return 0;
    }
    for (int i = width / 32; i < 64; i++)
        if (words[i] != 0xDEADBEEF) return 0;                  /* rien au-delà de la ligne */
    return 1;
}

int main(void)
{
    uint32_t table[256];
    uint8_t bytes[32];
    sc_init(table);
    CHECK(table[0x00] == 0);
    CHECK(table[0x80] == 0x7);                                   /* pixel de gauche -> bits 0-2 */
    CHECK(table[0x01] == 0x7u << 21);
    CHECK(table[0xFF] == 0xFFFFFF);

    for (int i = 0; i < 32; i++) bytes[i] = (uint8_t)(i * 37 + 11);
    CHECK(check_line(table, bytes, 800));                        /* 800x480 : marge de 16 pixels */
    CHECK(check_line(table, bytes, 768));                        /* sans marge */
    for (int i = 0; i < 32; i++) bytes[i] = 0xFF;
    CHECK(check_line(table, bytes, 800));
    for (int i = 0; i < 32; i++) bytes[i] = (uint8_t)(i & 1 ? 0x81 : 0x18);
    CHECK(check_line(table, bytes, 800));

    CHECK(sc_source_line(0, 480) == 0);
    CHECK(sc_source_line(479, 480) == 255);
    int ok = 1, prev = -1;
    int count[256] = {0};
    for (int d = 0; d < 480; d++) {
        int y = sc_source_line(d, 480);
        ok &= y == prev || y == prev + 1;                        /* monotone, sans saut */
        prev = y;
        count[y]++;
    }
    CHECK(ok);
    ok = 1;
    for (int y = 0; y < 256; y++) ok &= count[y] == 1 || count[y] == 2;
    CHECK(ok);                                                   /* chaque ligne affichée 1 ou 2 fois */

    /* Plans de couleur : rouge en x = 0, jaune (rouge + vert) en x = 1, blanc en x = n - 1, centrés dans 960. */
    uint8_t cols[768] = {0};
    uint32_t r[30], g[30], b[30];
    cols[0] = 1; cols[1] = 3; cols[767] = 7;
    sc_planes(cols, 768, 960, r, g, b);
    int left = (960 - 768) / 2;
    CHECK(pixel(r, left) && !pixel(g, left) && !pixel(b, left));
    CHECK(pixel(r, left + 1) && pixel(g, left + 1) && !pixel(b, left + 1));
    CHECK(pixel(r, left + 767) && pixel(g, left + 767) && pixel(b, left + 767));
    int on = 0;
    for (int x = 0; x < 960; x++) on += pixel(r, x) + pixel(g, x) + pixel(b, x);
    CHECK(on == 1 + 2 + 3);                                      /* rien d'autre, marges comprises */
    CHECK(check_line(table, bytes, 960));                        /* écran de base en 960 : marge de 96 */

    printf("---- scale : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
