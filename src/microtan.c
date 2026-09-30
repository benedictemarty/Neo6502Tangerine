/* SPDX-License-Identifier: EUPL-1.2 */
#include "microtan.h"

#include <string.h>

void mt_init(mt_machine *m, const uint8_t *rom, const uint8_t *charset, uint32_t ram_size)
{
    memset(m, 0, sizeof(*m));
    if (rom)
        memcpy(m->rom, rom, MT_ROM_SIZE);
    if (charset)
        memcpy(m->charset, charset, MT_CHARSET_SIZE);
    if (ram_size > MT_IO_BASE)
        ram_size = MT_IO_BASE;
    if (ram_size < MT_VRAM_BASE + MT_VRAM_SIZE)
        ram_size = MT_VRAM_BASE + MT_VRAM_SIZE;
    m->ram_size = ram_size;
    mt_reset(m);
}

void mt_reset(mt_machine *m)
{
    m->chunky = false;
    m->kbd_int = false;
    m->nmi_countdown = -1;
}

static bool is_ram(const mt_machine *m, uint16_t addr)
{
    return addr < m->ram_size;
}

uint8_t mt_peek(const mt_machine *m, uint16_t addr)
{
    if (addr >= MT_ROM_BASE)
        return m->rom[addr - MT_ROM_BASE];
    if (is_ram(m, addr))
        return m->mem[addr];
    if (addr >= MT_IO_BASE && (addr & 3) == 3)
        return (uint8_t)(m->kbd_ascii | (m->kbd_int ? 0x80 : 0x00));
    return 0xFF;
}

uint8_t mt_read(mt_machine *m, uint16_t addr)
{
    if (addr >= MT_IO_BASE && addr <= MT_IO_END && (addr & 3) == 0)
        m->chunky = true;               /* $BFF0 : lecture active le chunky */
    return mt_peek(m, addr);
}

void mt_write(mt_machine *m, uint16_t addr, uint8_t value)
{
    if (addr >= MT_IO_BASE && addr <= MT_IO_END) {
        switch (addr & 3) {
        case 0: m->kbd_int = false; break;                  /* acquittement clavier */
        case 1: m->nmi_countdown = MT_NMI_DELAY; break;     /* NMI retardée */
        case 2: m->keypad_col = value; break;               /* colonne clavier hexa */
        case 3: m->chunky = false; break;                   /* chunky désactivé */
        }
        return;
    }
    if (!is_ram(m, addr))
        return;                                             /* ROM ou bus ouvert */
    m->mem[addr] = value;
    if (addr >= MT_VRAM_BASE && addr < MT_VRAM_BASE + MT_VRAM_SIZE)
        m->chunky_cell[addr - MT_VRAM_BASE] = m->chunky;
}

void mt_key(mt_machine *m, uint8_t ascii)
{
    m->kbd_ascii = ascii & 0x7F;
    m->kbd_int = true;
}

bool mt_irq(const mt_machine *m)
{
    return m->kbd_int;
}

bool mt_tick(mt_machine *m, int cycles)
{
    if (m->nmi_countdown < 0)
        return false;
    m->nmi_countdown -= cycles;
    if (m->nmi_countdown > 0)
        return false;
    m->nmi_countdown = -1;
    return true;
}

/* Ligne d'un caractère chunky : 4 bandes de 4 lignes, 2 blocs de 4 pixels par bande. */
static uint8_t chunky_row(uint8_t code, int row)
{
    static const uint8_t pattern[4] = { 0x00, 0xF0, 0x0F, 0xFF };
    return pattern[(code >> ((row / 4) * 2)) & 3];
}

void mt_render(const mt_machine *m, uint8_t *pixels)
{
    for (int cell = 0; cell < MT_COLS * MT_ROWS; cell++) {
        uint8_t code = m->mem[MT_VRAM_BASE + cell];
        int x0 = (cell % MT_COLS) * 8;
        int y0 = (cell / MT_COLS) * 16;
        for (int row = 0; row < 16; row++) {
            uint8_t bits;
            if (m->chunky_cell[cell])
                bits = chunky_row(code, row);
            else if (code < 0x80)
                bits = m->charset[code * 16 + row];
            else
                bits = 0x00;            /* générateur programmable : non émulé */
            uint8_t *p = pixels + (y0 + row) * MT_SCREEN_W + x0;
            for (int x = 0; x < 8; x++)
                p[x] = (bits >> (7 - x)) & 1;
        }
    }
}
