/* SPDX-License-Identifier: EUPL-1.2 */
#include "mpvdu.h"

#include <string.h>

/* Accès du 6502 à la RAM vidéo (défilement de TANBUG V3B) : en RAM sur le RP2040. */
#ifdef MT_PICO
#define MV_HOT __attribute__((section(".time_critical.mpvdu")))
#else
#define MV_HOT
#endif

/* Masques d'écriture du MC6845 (MAME mc6845.cpp, register_w). */
static const uint8_t reg_mask[18] = {
    0xFF, 0xFF, 0xFF, 0xFF, 0x7F, 0x1F, 0x7F, 0x7F, 0xFF, 0x1F, 0x7F, 0x1F, 0x3F, 0xFF, 0x3F, 0xFF, 0x00, 0x00,
};

void mv_init(mpvdu *v)
{
    memset(v, 0, sizeof *v);
}

MV_HOT uint8_t mv_read(const mpvdu *v, uint16_t addr)
{
    if ((addr & 0xFFF0) == MV_CRTC) {
        if (!(addr & 1))
            return 0x00;                                 /* statut : aucun bit sur un MC6845 */
        switch (v->latch) {                               /* R14-R17 seuls lisibles, les autres : 0 */
        case 14: case 15: case 16: case 17: return v->reg[v->latch];
        default: return 0x00;
        }
    }
    return v->ram[addr & (MV_SIZE - 1)];
}

MV_HOT void mv_write(mpvdu *v, uint16_t addr, uint8_t value)
{
    v->ram[addr & (MV_SIZE - 1)] = value;
    if ((addr & 0xFFF0) == MV_CRTC) {
        if (!(addr & 1))
            v->latch = value & 0x1F;
        else if (v->latch < 16)                          /* R16-R17 : crayon optique, en lecture seule */
            v->reg[v->latch] = value & reg_mask[v->latch];
    }
}

