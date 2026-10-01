/* SPDX-License-Identifier: EUPL-1.2 */
#include "scale.h"

#include <string.h>

#ifdef MT_PICO
#define SC_HOT __attribute__((section(".time_critical.scale")))
#else
#define SC_HOT
#endif

void sc_init(uint32_t table[256])
{
    for (int v = 0; v < 256; v++) {
        uint32_t w = 0;
        for (int x = 0; x < 8; x++)
            if (v & (0x80 >> x))
                w |= ((1u << SC_SCALE_X) - 1) << (x * SC_SCALE_X);
        table[v] = w;
    }
}

SC_HOT void sc_line(const uint32_t table[256], const uint8_t bytes[32], uint32_t *words, int width)
{
    /* Chaque mot est écrit une seule fois (accumulateur), sans remise à zéro préalable : pas de memset,
     * qui est en flash sur le RP2040 ; le cœur 1 (vidéo) ne doit rien exécuter en flash, sinon, quand le
     * cœur 0 sollicite la flash (USB, clavier, jeux), la ligne arrive en retard (trait rouge). */
    static volatile uint32_t zero;                    /* lu à chaque tour : GCC n'en fait pas un memset */
    int left = (width - 256 * SC_SCALE_X) / 2;       /* pixels de marge à gauche */
    int w = 0;
    while (left >= 32) { words[w++] = zero; left -= 32; }
    uint32_t acc = 0;                                 /* bits pas encore écrits */
    int n = left;                                     /* nombre de ces bits (les premiers sont la marge) */
    for (int col = 0; col < 32; col++) {
        uint32_t v = table[bytes[col]];               /* 8 * SC_SCALE_X = 24 bits */
        if (n + 8 * SC_SCALE_X < 32) {
            acc |= v << n;
            n += 8 * SC_SCALE_X;
        } else {
            words[w++] = acc | (v << n);              /* n > 0 ici : n + 24 >= 32 */
            acc = n ? v >> (32 - n) : 0;
            n = n + 8 * SC_SCALE_X - 32;
        }
    }
    if (w < width / 32) { words[w++] = acc; }         /* reste de l'image puis marge droite */
    while (w < width / 32) words[w++] = zero;
}

int sc_source_line(int d, int height)
{
    return d * 256 / height;
}

SC_HOT void sc_planes(const uint8_t *colours, int n, int width, uint32_t *red, uint32_t *green, uint32_t *blue)
{
    static volatile uint32_t zero;                    /* pas de memset (en flash sur le RP2040) */
    int words = width / 32, left = (width - n) / 2;
    for (int i = 0; i < words; i++) { red[i] = zero; green[i] = zero; blue[i] = zero; }
    for (int x = 0; x < n; x++) {
        uint8_t c = colours[x];
        if (!c) continue;
        unsigned p = (unsigned)(left + x), w = p >> 5;
        uint32_t m = 1u << (p & 31);
        if (c & 1) red[w] |= m;
        if (c & 2) green[w] |= m;
        if (c & 4) blue[w] |= m;
    }
}
