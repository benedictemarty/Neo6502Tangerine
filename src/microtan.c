/* SPDX-License-Identifier: EUPL-1.2 */
#include "microtan.h"

#include <string.h>

/* Fonctions appelées à chaque cycle : en RAM sur le RP2040 (section .time_critical du SDK). */
#ifdef MT_PICO
#define MT_HOT __attribute__((section(".time_critical.microtan")))
#else
#define MT_HOT
#endif

/* Étendue de la RAM servie par le chemin court de mt_read et mt_write. */
static void update_ram_fast(mt_machine *m)
{
    uint32_t end = m->ram_size;
    if (m->tanram && end >= 0x2000)                 /* TANRAM prolonge alors la RAM sans trou */
        end = MT_RAM_MAX;
    m->ram_fast = end < MT_FAST_END ? end : MT_FAST_END;
}

void mt_init(mt_machine *m, const uint8_t *rom, const uint8_t *charset, uint32_t ram_size)
{
    memset(m, 0, sizeof(*m));
    if (rom)
        memcpy(m->rom, rom, MT_ROM_SIZE);
    if (charset)
        memcpy(m->charset, charset, MT_CHARSET_SIZE);
    if (ram_size > MT_RAM_MAX)
        ram_size = MT_RAM_MAX;
    if (ram_size < MT_VRAM_BASE + MT_VRAM_SIZE)
        ram_size = MT_VRAM_BASE + MT_VRAM_SIZE;
    m->ram_size = ram_size;
    update_ram_fast(m);
    mt_reset(m);
}

void mt_reset(mt_machine *m)
{
    m->boot_vector = -1;
    m->boot_exit = -1;
    m->boot_jump = -1;
    m->boot_code = NULL;
    m->chunky = false;
    m->kbd_int = false;
    m->nmi_countdown = -1;
    if (m->sound)
        bd_reset(&m->snd);
    if (m->disk)
        td_reset(m->disk);
    if (m->tanex) {
        for (int i = 0; i < 2; i++) {
            via_reset(&m->via[i]);              /* latches et compteurs gardés (fiche Rockwell) */
            via_set_cb2_input(&m->via[i], true);  /* MAME tanex.cpp : write_cb2(1) au reset */
        }
        m->acia_command = m->acia_control = 0;
    }
}

void mt_enable_colour_vdu(mt_machine *m)
{
    m->colour_vdu = true;
    mv_init(&m->cvdu);
}

void mt_enable_sound(mt_machine *m, uint32_t sample_rate_q8, bd_sample_fn on_sample, void *user)
{
    m->sound = true;
    bd_init(&m->snd, sample_rate_q8, on_sample, user);
}

void mt_enable_tandos(mt_machine *m, tandos *t, const uint8_t *rom)
{
    td_init(t, rom);
    m->disk = t;
}

void mt_enable_tanram(mt_machine *m)
{
    m->tanram = true;
    update_ram_fast(m);
}

void mt_attach_tape(mt_machine *m, mt_tape *t)
{
    m->tape = t;
}

void mt_enable_tanex(mt_machine *m, const uint8_t *rom)
{
    m->tanex = true;
    if (rom)
        memcpy(m->tanex_rom, rom, MT_TANEX_ROM_SIZE);
    if (m->ram_size < MT_TANEX_RAM_END)
        m->ram_size = MT_TANEX_RAM_END;
    update_ram_fast(m);
    for (int i = 0; i < 2; i++) {
        /* VIA unique du socle, réglée comme MAME (golden) : compteurs qui décomptent dès la mise sous
         * tension (mooncresta lit T1/T2 jamais écrits ; non mesuré sur le vrai circuit) et latch T1 à
         * $B5F3 (6522via.cpp, device_start : valeurs relevées sur un VIC-20). Fin d'un monostable : comme
         * le matériel (rechargement depuis le latch), pas comme MAME (FFFF) : d'où l'écart du son de berzerk. */
        via_init(&m->via[i]);
        m->via[i].t1_latch = 0xB5F3;
        via_set_free_counters(&m->via[i], true);
    }
    mt_reset(m);
}

/* Registres TANEX : 0 = VIA n° 1, 1 = ACIA, 2 = VIA n° 2, -1 = autre. */
MT_HOT static int tanex_io(const mt_machine *m, uint16_t addr)
{
    if (!m->tanex || addr < 0xBFC0 || addr > 0xBFEF)
        return -1;
    return (addr - 0xBFC0) >> 4;
}

/*
 * ACIA 6551 minimale : aucune liaison série. Statut lu $60 (DSR et DCD inactifs, TDRE masqué car
 * CTS inactif), comme MAME sans périphérique RS-232 ; donnée reçue $00.
 */
MT_HOT static uint8_t acia_peek(const mt_machine *m, uint16_t addr)
{
    switch (addr & 3) {
    case 0:  return 0x00;
    case 1:  return 0x60;
    case 2:  return m->acia_command;
    default: return m->acia_control;
    }
}

MT_HOT static void acia_write(mt_machine *m, uint16_t addr, uint8_t value)
{
    switch (addr & 3) {
    case 1: m->acia_command &= (uint8_t)~0x1F; break;          /* reset programmé */
    case 2: m->acia_command = value; break;
    case 3: m->acia_control = value; break;
    default: break;                                            /* donnée émise : perdue */
    }
}

MT_HOT static bool is_ram(const mt_machine *m, uint16_t addr)
{
    return addr < m->ram_size || (m->tanram && addr >= 0x2000 && addr < MT_RAM_MAX);
}

MT_HOT uint8_t mt_peek(const mt_machine *m, uint16_t addr)
{
    if (m->boot_code) {
        if (m->boot_vector >= 0 && (addr == 0xFFFC || addr == 0xFFFD))
            return (uint8_t)(addr == 0xFFFC ? m->boot_vector : m->boot_vector >> 8);
        if (addr >= m->boot_base && addr < m->boot_base + m->boot_len)
            return m->boot_code[addr - m->boot_base];
    }
    if (addr >= MT_ROM_BASE)
        return m->rom[addr - MT_ROM_BASE];
    if (m->colour_vdu && mv_owns(addr))
        return mv_read(&m->cvdu, addr);
    if (m->disk && td_owns(addr))
        return td_peek(m->disk, addr);
    if (is_ram(m, addr))
        return m->mem[addr];
    if (m->sound && addr >= 0xBC00 && addr <= 0xBC03)
        return addr & 1 ? m->snd.ay[(addr >> 1) & 1].reg[m->snd.ay[(addr >> 1) & 1].addr & 15] : 0xFF;
    if (m->tanex) {
        if (addr >= MT_TANEX_ROM_BASE)
            return m->tanex_rom[addr - MT_TANEX_ROM_BASE];
        switch (tanex_io(m, addr)) {
        case 0: return via_peek(&m->via[0], (uint8_t)addr);
        case 1: return acia_peek(m, addr);
        case 2: return via_peek(&m->via[1], (uint8_t)addr);
        default: break;
        }
    }
    if (addr >= MT_IO_BASE && (addr & 3) == 3)
        return (uint8_t)((m->kbd_absent ? 0x7F : m->kbd_ascii) | (m->kbd_int ? 0x80 : 0x00));
    return 0xFF;
}

MT_HOT uint8_t mt_read_io(mt_machine *m, uint16_t addr)
{
    if (m->boot_code) {
        if (addr == 0xFFFD && m->boot_vector >= 0) {               /* vecteur servi une fois */
            uint8_t hi = (uint8_t)(m->boot_vector >> 8);
            m->boot_vector = -1;
            return hi;
        }
        /* PC n'est guetté qu'après le JMP de l'amorce : au reset, le W65C02 relit l'adresse où il se trouvait,
         * qui peut être PC (Othello et Lunar Lander reprennent dans la boucle clavier de TANBUG, $FE05). */
        if (m->boot_vector < 0) {
            if (m->boot_jump >= 0) {
                if ((int32_t)addr == m->boot_jump)
                    m->boot_jump = -1;                              /* octet fort du JMP lu : PC suit */
            } else if ((int32_t)addr == m->boot_exit) {            /* l'amorce saute au jeu */
                m->mem[m->boot_restore_addr] = m->boot_restore_val;
                m->boot_code = NULL;
                m->boot_exit = -1;
            }
        }
    }
    if (m->sound && addr >= 0xBC00 && addr <= 0xBC03)
        return bd_read(&m->snd, addr);
    if (m->disk && td_owns(addr))
        return td_read(m->disk, addr);
    switch (tanex_io(m, addr)) {
    case 0: return via_read(&m->via[0], (uint8_t)addr);
    case 2: return via_read(&m->via[1], (uint8_t)addr);
    default: break;
    }
    if (addr >= MT_IO_BASE && addr <= MT_IO_END && (addr & 3) == 0)
        m->chunky = true;               /* $BFF0 : lecture active le chunky */
    return mt_peek(m, addr);
}

MT_HOT void mt_write_io(mt_machine *m, uint16_t addr, uint8_t value)
{
    if (m->sound && addr >= 0xBC00 && addr <= 0xBC03) {
        bd_write(&m->snd, addr, value);
        return;
    }
    if (m->disk && td_owns(addr)) {
        td_write(m->disk, addr, value);
        return;
    }
    switch (tanex_io(m, addr)) {
    case 0: via_write(&m->via[0], (uint8_t)addr, value); return;
    case 1: acia_write(m, addr, value); return;
    case 2: via_write(&m->via[1], (uint8_t)addr, value); return;
    default: break;
    }
    if (addr >= MT_IO_BASE && addr <= MT_IO_END) {
        switch (addr & 3) {
        case 0: m->kbd_int = false; break;                  /* acquittement clavier */
        case 1: m->nmi_countdown = MT_NMI_DELAY; break;     /* NMI retardée */
        case 2: m->keypad_col = value; break;               /* colonne clavier hexa */
        case 3: m->chunky = false; break;                   /* chunky désactivé */
        }
        return;
    }
    if (m->colour_vdu && mv_owns(addr)) {
        mv_write(&m->cvdu, addr, value);
        return;
    }
    if (!is_ram(m, addr))
        return;                                             /* ROM ou bus ouvert */
    m->mem[addr] = value;
    if (addr >= MT_VRAM_BASE && addr < MT_VRAM_BASE + MT_VRAM_SIZE)
        m->chunky_cell[addr - MT_VRAM_BASE] = m->chunky;
}

MT_HOT void mt_key(mt_machine *m, uint8_t ascii)
{
    m->kbd_ascii = ascii & 0x7F;
    m->kbd_int = true;
}

MT_HOT bool mt_tick(mt_machine *m, int cycles)
{
    bool nmi = false;
    for (int i = 0; i < cycles; i++)
        if (mt_cycle(m))
            nmi = true;
    return nmi;
}

/* Ligne d'un caractère chunky : 4 bandes de 4 lignes, 2 blocs de 4 pixels par bande (00 vide, 01 gauche,
 * 10 droite, 11 plein). Calculée sans table : une table constante serait en flash sur le RP2040, lue par
 * le cœur 1 (vidéo) à chaque case chunky ; ces lectures XIP s'allongent quand le cœur 0 sollicite la flash
 * et font arriver la ligne en retard (traits rouges en jeu, trouvé par tools/core1_flash.py de reload). */
MT_HOT static uint8_t chunky_row(uint8_t code, int row)
{
    unsigned p = (code >> ((row / 4) * 2)) & 3;
    return (uint8_t)(((p & 1) ? 0xF0 : 0) | ((p & 2) ? 0x0F : 0));
}

MT_HOT void mt_render_line(const mt_machine *m, int y, uint8_t *bytes)
{
    int row = y & 15, base = (y >> 4) * MT_COLS;
    for (int col = 0; col < MT_COLS; col++) {
        int cell = base + col;
        uint8_t code = m->mem[MT_VRAM_BASE + cell];
        if (m->chunky_cell[cell])
            bytes[col] = chunky_row(code, row);
        else if (code < 0x80)
            bytes[col] = m->charset[code * 16 + row];
        else
            bytes[col] = 0x00;          /* générateur programmable : non émulé */
    }
}

void mt_render(const mt_machine *m, uint8_t *pixels)
{
    uint8_t line[MT_COLS];
    for (int y = 0; y < MT_SCREEN_H; y++) {
        mt_render_line(m, y, line);
        uint8_t *p = pixels + y * MT_SCREEN_W;
        for (int x = 0; x < MT_SCREEN_W; x++)
            p[x] = (line[x >> 3] >> (7 - (x & 7))) & 1;
    }
}
