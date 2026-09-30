/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Cœur portable de la carte Microtan 65 (sans dépendance Pico ni hôte).
 *
 * Carte mémoire (référence MAME, driver mt65) :
 *   $0000-$03FF  RAM (taille configurable), dont $0200-$03FF RAM vidéo 32x16
 *   $BFF0-$BFFF  registres (répétés modulo 4)
 *   $F800-$FFFF  ROM moniteur (2 Ko)
 *   ailleurs     bus ouvert : lecture $FF, écriture ignorée
 */
#ifndef MICROTAN_H
#define MICROTAN_H

#include <stdbool.h>
#include <stdint.h>

#define MT_ROM_BASE      0xF800
#define MT_ROM_SIZE      0x0800
#define MT_VRAM_BASE     0x0200
#define MT_VRAM_SIZE     0x0200
#define MT_IO_BASE       0xBFF0
#define MT_IO_END        0xBFFF
#define MT_CHARSET_SIZE  0x0800
#define MT_COLS          32
#define MT_ROWS          16
#define MT_SCREEN_W      (MT_COLS * 8)
#define MT_SCREEN_H      (MT_ROWS * 16)
#define MT_NMI_DELAY     8          /* cycles entre l'écriture $BFF1 et la NMI */

typedef struct {
    uint8_t  mem[0x10000];          /* RAM (seule la zone < ram_size est utilisée) */
    uint8_t  rom[MT_ROM_SIZE];
    uint8_t  charset[MT_CHARSET_SIZE];
    uint8_t  chunky_cell[MT_VRAM_SIZE]; /* mode chunky mémorisé à l'écriture de chaque cellule */
    uint32_t ram_size;
    bool     chunky;                /* mode chunky courant */
    uint8_t  kbd_ascii;
    bool     kbd_int;               /* drapeau d'interruption clavier (ligne IRQ) */
    uint8_t  keypad_col;
    int      nmi_countdown;         /* < 0 : aucune NMI en attente */
} mt_machine;

void    mt_init(mt_machine *m, const uint8_t *rom, const uint8_t *charset, uint32_t ram_size);
void    mt_reset(mt_machine *m);

uint8_t mt_read(mt_machine *m, uint16_t addr);   /* accès CPU, avec effets de bord */
uint8_t mt_peek(const mt_machine *m, uint16_t addr); /* lecture sans effet de bord */
void    mt_write(mt_machine *m, uint16_t addr, uint8_t value);

void    mt_key(mt_machine *m, uint8_t ascii);    /* frappe clavier ASCII */
bool    mt_irq(const mt_machine *m);             /* état de la ligne IRQ (actif = true) */
bool    mt_tick(mt_machine *m, int cycles);      /* avance le temps ; true si une NMI doit être émise */

/* Rendu 256x256, un octet par pixel (0 ou 1). */
void    mt_render(const mt_machine *m, uint8_t *pixels);
/* Ligne y (0-255) : 32 octets, bit 7 = pixel de gauche (utilisé par le firmware, ligne à ligne). */
void    mt_render_line(const mt_machine *m, int y, uint8_t *bytes);

#endif
