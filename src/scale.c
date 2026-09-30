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
    memset(words, 0, (size_t)width / 8);
    unsigned bit = (unsigned)(width - 256 * SC_SCALE_X) / 2;
    for (int col = 0; col < 32; col++, bit += 8 * SC_SCALE_X) {
        uint32_t v = table[bytes[col]];
        unsigned w = bit >> 5, sh = bit & 31;
        words[w] |= v << sh;
        if (sh > 32 - 8 * SC_SCALE_X)
            words[w + 1] |= v >> (32 - sh);
    }
}

int sc_source_line(int d, int height)
{
    return d * 256 / height;
}
