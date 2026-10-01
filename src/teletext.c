/* SPDX-License-Identifier: EUPL-1.2 */
#include "teletext.h"

#include "bbc_teletext_font.h"

#ifdef MT_PICO
#define TT_HOT __attribute__((section(".time_critical.teletext")))
#define TT_RAM __attribute__((section(".data.teletext")))
#else
#define TT_HOT
#define TT_RAM
#endif

/* Police en RAM : 96 caractères ($20-$7F) x 10 lignes de 5 bits (bit 4 à gauche) ; la 10e ligne est vide. */
static uint8_t TT_RAM font[96][10];

void tt_init(void)
{
    for (int c = 0; c < 96; c++)
        for (int r = 0; r < 10; r++)
            font[c][r] = r < 9 ? bbc_teletext_font[c][r] : 0;
}

/* MAME get_rom_data : ligne row (0-19) du caractère, 5 points doublés -> 10 bits (bits 9-0, bit 9 à gauche
 * après les 2 bits de marge 11-10). */
TT_HOT static uint16_t rom_data(uint8_t code, int row)
{
    if (row < 0 || row >= 20 || code < 0x20) return 0;
    uint16_t c = font[code - 0x20][row >> 1];
    return (uint16_t)(((c & 0x01) * 0x03) + ((c & 0x02) * 0x06) + ((c & 0x04) * 0x0C) +
                      ((c & 0x08) * 0x18) + ((c & 0x10) * 0x30));
}

TT_HOT static uint16_t rounding(uint16_t a, uint16_t b)
{
    return (uint16_t)(a | ((a >> 1) & b & ~(b >> 1)) | ((a << 1) & b & ~(b << 1)));
}

/* MAME get_gfx_data : mosaïque 2 x 3 (bits 0, 1 / 2, 3 / 4, 6). */
TT_HOT static uint16_t gfx_data(uint8_t data, int row, bool separated)
{
    uint16_t c = 0;
    switch (row >> 1) {
    case 0: case 1: case 2:
        if ((row >> 1) == 2 && separated) break;
        c = (uint16_t)(((data & 0x01) ? 0xFC0 : 0) + ((data & 0x02) ? 0x03F : 0));
        break;
    case 3: case 4: case 5: case 6:
        if ((row >> 1) == 6 && separated) break;
        c = (uint16_t)(((data & 0x04) ? 0xFC0 : 0) + ((data & 0x08) ? 0x03F : 0));
        break;
    default:
        if ((row >> 1) == 9 && separated) break;
        c = (uint16_t)(((data & 0x10) ? 0xFC0 : 0) + ((data & 0x40) ? 0x03F : 0));
        break;
    }
    if (separated) c &= 0x3CF;
    return c;
}

static uint8_t vram(const mpvdu *v, unsigned addr) { return v->ram[addr & (MV_SIZE - 1)]; }

void tt_frame_rows(const mpvdu *v, bool bottom[TT_ROWS])
{
    unsigned start = mv_start(v);
    bool prev_bottom = false;
    for (int r = 0; r < TT_ROWS; r++) {
        bool prev_dbl = false;                       /* la rangée du dessus contenait-elle une double hauteur ? */
        if (r > 0 && !prev_bottom)
            for (int c = 0; c < TT_COLS; c++)
                if ((vram(v, start + (unsigned)(r - 1) * TT_COLS + (unsigned)c) & 0x7F) == 0x0D) prev_dbl = true;
        bottom[r] = prev_bottom ? false : prev_dbl;  /* MAME lose_w : une moitié basse n'en engendre pas */
        prev_bottom = bottom[r];
    }
}

TT_HOT void tt_render_line(const mpvdu *v, const bool bottom[TT_ROWS], int y, unsigned frame, uint8_t *out)
{
    int sy = y / TT_CHAR_H, ra = y % TT_CHAR_H;
    bool bot = bottom[sy];
    unsigned base = mv_start(v) + (unsigned)(bot ? sy - 1 : sy) * TT_COLS;
    unsigned cursor = mv_cursor(v);
    /* Curseur du MC6845 (R10 bits 6-5 : 00 fixe, 01 absent, 10 clignote /16, 11 clignote /32 ; lignes R10-R11). */
    uint8_t r10 = v->reg[10], mode = (r10 >> 5) & 3;
    bool cursor_on = mode == 0 || (mode == 2 && (frame & 8)) || (mode == 3 && (frame & 16));
    int cr = ra >> 1;
    if (cr < (r10 & 0x1F) || cr > (v->reg[11] & 0x1F)) cursor_on = false;

    uint8_t fg = 7, bg = 0, held = 0x20;
    bool graphics = false, separated = false, flash = false, hold = false, dbl = false;
    bool held_sep = false, next_sep = false, next_gfx = false;

    for (int col = 0; col < TT_COLS; col++) {
        unsigned addr = base + (unsigned)col;
        uint8_t raw = vram(v, addr), data = raw & 0x7F;
        bool dbl_prev = dbl, flash_prev = flash, gfx_prev = graphics, hold_prev = hold;
        uint8_t prev_col = fg;
        bool cur_gfx = next_gfx, cur_sep = next_sep;

        if (data < 0x20) {                          /* contrôle (MAME process_control_character) */
            switch (data) {
            case 0x01: case 0x02: case 0x03: case 0x04: case 0x05: case 0x06: case 0x07:
                graphics = false; fg = data & 7; next_gfx = false; break;
            case 0x08: flash = true; break;
            case 0x09: flash = false; break;
            case 0x0C: dbl = false; break;
            case 0x0D: dbl = true; break;
            case 0x11: case 0x12: case 0x13: case 0x14: case 0x15: case 0x16: case 0x17:
                graphics = true; fg = data & 7; next_gfx = true; next_sep = separated; break;
            case 0x18: fg = prev_col = bg; break;
            case 0x19: separated = false; next_sep = false; break;
            case 0x1A: separated = true; next_sep = graphics; break;
            case 0x1C: bg = 0; break;
            case 0x1D: bg = fg; break;
            case 0x1E: hold = true; break;
            case 0x1F: hold = false; break;
            default: break;
            }
            if (gfx_prev && (hold_prev || hold) && dbl == dbl_prev) {
                data = held;
                if (data >= 0x40 && data < 0x60) data = 0x20;
                cur_gfx = true; cur_sep = held_sep;
            } else {
                held = 0x20;
                data = 0x20;
            }
        } else if (graphics) {
            if (data & 0x20) { held = data; held_sep = cur_sep; }
        } else {
            held = 0x20;
        }

        int r = ra;
        if (dbl_prev) { r >>= 1; if (bot) r += 10; }
        if (flash_prev && !(frame & 0x30)) data = 0x20;
        if (bot && !dbl) data = 0x20;

        uint16_t bits;
        if (!cur_gfx || !(data & 0x20))
            bits = rounding(rom_data(data, r), rom_data(data, r + ((r & 1) ? 1 : -1)));
        else
            bits = gfx_data(data, r, cur_sep);

        uint8_t inv = (uint8_t)(((raw & 0x80) ? 7 : 0) ^ ((cursor_on && addr == cursor) ? 7 : 0));
        uint8_t on = (uint8_t)(prev_col ^ inv), off = (uint8_t)(bg ^ inv);
        for (int b = 11; b >= 0; b--)
            *out++ = (bits >> b) & 1 ? on : off;
    }
}
