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

/* Motifs précalculés (tt_init), dans l'ordre des plans (bit 0 = pixel de gauche) : caractères arrondis par
 * ligne (0-19), mosaïques contiguës et séparées. Le rendu d'une ligne n'est plus qu'une lecture par case :
 * le calcul de l'arrondi à chaque ligne dépassait le budget de rendu sur le RP2040 (80,9 µs par ligne,
 * mesuré sur la carte en v0.24.0, pour ~59 µs). */
static uint16_t TT_RAM glyph[96][TT_CHAR_H];
static uint16_t TT_RAM mosaic[2][64][TT_CHAR_H];

static uint16_t rom_data(uint8_t code, int row);
static uint16_t rounding(uint16_t a, uint16_t b);
static uint16_t gfx_data(uint8_t data, int row, bool separated);

static uint16_t reverse12(uint16_t b)
{
    uint16_t r = 0;
    for (int i = 0; i < 12; i++) if (b & (1u << i)) r |= (uint16_t)(1u << (11 - i));
    return r;
}

void tt_init(void)
{
    for (int c = 0; c < 96; c++)
        for (int r = 0; r < 10; r++)
            font[c][r] = r < 9 ? bbc_teletext_font[c][r] : 0;
    for (int c = 0; c < 96; c++)
        for (int r = 0; r < TT_CHAR_H; r++) {
            uint8_t code = (uint8_t)(0x20 + c);
            glyph[c][r] = reverse12(rounding(rom_data(code, r), rom_data(code, r + ((r & 1) ? 1 : -1))) & 0xFFF);
        }
    for (int sep = 0; sep < 2; sep++)
        for (int i = 0; i < 64; i++)
            for (int r = 0; r < TT_CHAR_H; r++) {
                uint8_t data = (uint8_t)(0x20 | (i & 0x1F) | ((i & 0x20) << 1));   /* index -> code (bits 0-4, 6) */
                mosaic[sep][i][r] = reverse12(gfx_data(data, r, sep) & 0xFFF);
            }
}

/* MAME get_rom_data : ligne row (0-19) du caractère, 5 points doublés -> 10 bits (bits 9-0, bit 9 à gauche
 * après les 2 bits de marge 11-10). */
static uint16_t rom_data(uint8_t code, int row)
{
    if (row < 0 || row >= 20 || code < 0x20) return 0;
    uint16_t c = font[code - 0x20][row >> 1];
    return (uint16_t)(((c & 0x01) * 0x03) + ((c & 0x02) * 0x06) + ((c & 0x04) * 0x0C) +
                      ((c & 0x08) * 0x18) + ((c & 0x10) * 0x30));
}

static uint16_t rounding(uint16_t a, uint16_t b)
{
    return (uint16_t)(a | ((a >> 1) & b & ~(b >> 1)) | ((a << 1) & b & ~(b << 1)));
}

/* MAME get_gfx_data : mosaïque 2 x 3 (bits 0, 1 / 2, 3 / 4, 6). */
static uint16_t gfx_data(uint8_t data, int row, bool separated)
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

TT_HOT void tt_frame_rows(const mpvdu *v, bool bottom[TT_ROWS])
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

/* Une rangée de caractères : motif de 12 bits (bit 0 = pixel de gauche) et couleurs allumée / éteinte par case. */
typedef struct { uint16_t bits[TT_COLS]; uint8_t on[TT_COLS], off[TT_COLS]; } tt_cells;

TT_HOT static void render_cells(const mpvdu *v, const bool bottom[TT_ROWS], int y, unsigned frame, tt_cells *cells)
{
    /* y / 20 sans division (en flash sur le RP2040) : exact pour 0 <= y < 500 (vérifié). */
    int sy = (int)(((unsigned)y * 3277u) >> 16), ra = y - sy * TT_CHAR_H;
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
            if (data >= 0x01 && data <= 0x07) { graphics = false; fg = data & 7; next_gfx = false; }
            else if (data == 0x08) flash = true;
            else if (data == 0x09) flash = false;
            else if (data == 0x0C) dbl = false;
            else if (data == 0x0D) dbl = true;
            else if (data >= 0x11 && data <= 0x17) { graphics = true; fg = data & 7; next_gfx = true; next_sep = separated; }
            else if (data == 0x18) fg = prev_col = bg;
            else if (data == 0x19) { separated = false; next_sep = false; }
            else if (data == 0x1A) { separated = true; next_sep = graphics; }
            else if (data == 0x1C) bg = 0;
            else if (data == 0x1D) bg = fg;
            else if (data == 0x1E) hold = true;
            else if (data == 0x1F) hold = false;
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
            bits = data < 0x20 ? 0 : glyph[data - 0x20][r];
        else
            bits = mosaic[cur_sep][(data & 0x1F) | ((data & 0x40) >> 1)][r];

        uint8_t inv = (uint8_t)(((raw & 0x80) ? 7 : 0) ^ ((cursor_on && addr == cursor) ? 7 : 0));
        cells->bits[col] = bits & 0xFFF;
        cells->on[col] = (uint8_t)(prev_col ^ inv);
        cells->off[col] = (uint8_t)(bg ^ inv);
    }
}

void tt_render_line(const mpvdu *v, const bool bottom[TT_ROWS], int y, unsigned frame, uint8_t *out)
{
    tt_cells cells;
    render_cells(v, bottom, y, frame, &cells);
    for (int col = 0; col < TT_COLS; col++)
        for (int b = 0; b < TT_CHAR_W; b++)
            *out++ = (cells.bits[col] >> b) & 1 ? cells.on[col] : cells.off[col];
}


TT_HOT void tt_render_planes(const mpvdu *v, const bool bottom[TT_ROWS], int y, unsigned frame, int width,
                             uint32_t *red, uint32_t *green, uint32_t *blue)
{
    static volatile uint32_t zero;                  /* pas de memset (en flash sur le RP2040) */
    tt_cells cells;
    uint32_t *plane[3] = { red, green, blue };
    int words = width / 32;
    for (int i = 0; i < words; i++) { red[i] = zero; green[i] = zero; blue[i] = zero; }
    render_cells(v, bottom, y, frame, &cells);
    unsigned pos = (unsigned)(width - TT_W) / 2;
    for (int col = 0; col < TT_COLS; col++, pos += TT_CHAR_W) {
        uint32_t rb = cells.bits[col];                 /* déjà dans l'ordre des plans */
        uint32_t nb = ~rb & 0xFFF;
        unsigned w = pos >> 5, sh = pos & 31;
        for (int p = 0; p < 3; p++) {
            uint32_t pat = (((cells.on[col] >> p) & 1) ? rb : 0) | (((cells.off[col] >> p) & 1) ? nb : 0);
            if (!pat) continue;
            plane[p][w] |= pat << sh;
            if (sh > 32 - TT_CHAR_W) plane[p][w + 1] |= pat >> (32 - sh);
        }
    }
}
