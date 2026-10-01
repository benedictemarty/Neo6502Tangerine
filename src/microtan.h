/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Cœur portable de la carte Microtan 65 (sans dépendance Pico ni hôte).
 *
 * Carte mémoire (référence MAME, driver mt65) :
 *   $0000-$03FF  RAM (taille configurable), dont $0200-$03FF RAM vidéo 32x16
 *   $BFF0-$BFFF  registres (répétés modulo 4)
 *   $F800-$FFFF  ROM moniteur (2 Ko)
 *   ailleurs     bus ouvert : lecture $FF, écriture ignorée
 *
 * Avec TANEX (mt_enable_tanex, référence MAME tanex.cpp) :
 *   $0400-$1FFF  RAM de TANEX (ram_size porté à $2000 au moins)
 *   $BFC0-$BFCF  VIA 6522 n° 1 (port A : joystick ; PB7 : sortie cassette ; CB2 : entrée cassette)
 *   $BFD0-$BFD3  ACIA 6551 (série), répétée jusqu'à $BFDF ; minimale (voir microtan.c)
 *   $BFE0-$BFEF  VIA 6522 n° 2
 *   $C000-$F7FF  ROM de TANEX (BASIC, Toolkit, XBUG : 14 Ko)
 *
 * Avec TANRAM (mt_enable_tanram, MAME tanram.cpp) : RAM $2000-$BBFF (40 Ko), indépendante de TANEX.
 * Avec la carte son Bulldog (mt_enable_sound, voir bulldog.h) : $BC00-$BC03, deux AY-3-8910.
 * Avec TANDOS (mt_enable_tandos, voir tandos.h) : $A800-$BBFF (ROM, RAM ; inhibe la RAM système), $BF90-$BF9F.
 */
#ifndef MICROTAN_H
#define MICROTAN_H

#include <stdbool.h>
#include <stdint.h>

#include "via6522.h"                 /* VIA unique du socle (src/chips/via6522.c de reload) */
#include "bulldog.h"
#include "mpvdu.h"
#include "tandos.h"
#include "tape.h"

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
#define MT_RAM_MAX       0xBC00     /* au-delà : E/S des cartes et ROM */
#define MT_TANEX_ROM_BASE 0xC000
#define MT_TANEX_ROM_SIZE 0x3800
#define MT_TANEX_RAM_END  0x2000

typedef struct {
    uint8_t  mem[0x10000];          /* RAM (seule la zone < ram_size est utilisée) */
    uint8_t  rom[MT_ROM_SIZE];
    uint8_t  charset[MT_CHARSET_SIZE];
    uint8_t  chunky_cell[MT_VRAM_SIZE]; /* mode chunky mémorisé à l'écriture de chaque cellule */
    uint32_t ram_size;
    bool     tanram;                /* carte TANRAM : RAM $2000-$BBFF */
    bool     chunky;                /* mode chunky courant */
    uint8_t  kbd_ascii;
    bool     kbd_absent;            /* pas de clavier : $BFF3 lit $7F (connecteur vide de MAME) */
    bool     kbd_int;               /* drapeau d'interruption clavier (ligne IRQ) */
    uint8_t  keypad_col;
    int      nmi_countdown;         /* < 0 : aucune NMI en attente */
    bool     tanex;                 /* carte TANEX présente */
    uint8_t  tanex_rom[MT_TANEX_ROM_SIZE];
    via6522_t via[2];               /* VIA n° 1 ($BFC0), n° 2 ($BFE0) */
    uint8_t  acia_command, acia_control;
    bool     colour_vdu;            /* Colour VDU de Mousepacket présente ($A000-$A7FF) */
    mpvdu    cvdu;
    bool     sound;                 /* carte son Bulldog présente */
    bulldog  snd;
    mt_tape *tape;                  /* cassette de TANEX (fournie par l'appelant), NULL : aucune */
    tandos  *disk;                  /* carte TANDOS (fournie par l'appelant), NULL : absente */
    /* Amorce de démarrage d'un instantané sur un vrai 6502 (voir snapshot.h) : vecteur de reset servi,
     * code servi en lecture seule, octet de pile restauré quand le 6502 atteint exit_pc. */
    int32_t  boot_vector;           /* < 0 : vecteur de la ROM */
    const uint8_t *boot_code;
    uint16_t boot_base, boot_len;
    int32_t  boot_exit;             /* adresse dont la lecture termine l'amorce ; < 0 : inactive */
    uint16_t boot_restore_addr;
    uint8_t  boot_restore_val;
} mt_machine;

void    mt_init(mt_machine *m, const uint8_t *rom, const uint8_t *charset, uint32_t ram_size);
void    mt_reset(mt_machine *m);
/* Ajoute TANEX : ROM de 14 Ko pour $C000-$F7FF, RAM jusqu'à $1FFF, deux VIA, ACIA. */
void    mt_enable_tanex(mt_machine *m, const uint8_t *rom);
/* Ajoute TANRAM : 40 Ko de RAM en $2000-$BBFF (MAME tanram.cpp). */
void    mt_enable_tanram(mt_machine *m);
/* Ajoute la carte son Bulldog ; on_sample reçoit sample_rate_q8 / 256 échantillons par seconde. */
/* Ajoute la Colour VDU (Mousepacket) : $A000-$A7FF, prioritaire sur la RAM système. */
void    mt_enable_colour_vdu(mt_machine *m);
void    mt_enable_sound(mt_machine *m, uint32_t sample_rate_q8, bd_sample_fn on_sample, void *user);
/* Ajoute TANDOS : `t` (initialisé ici avec la ROM de 4 Ko) reste à l'appelant (gros : cache de piste). */
void    mt_enable_tandos(mt_machine *m, tandos *t, const uint8_t *rom);
/* Branche la cassette sur la VIA n° 1 de TANEX (PB7 -> sortie, entrée -> CB2). */
void    mt_attach_tape(mt_machine *m, mt_tape *t);

uint8_t mt_read(mt_machine *m, uint16_t addr);   /* accès CPU, avec effets de bord */
uint8_t mt_peek(const mt_machine *m, uint16_t addr); /* lecture sans effet de bord */
void    mt_write(mt_machine *m, uint16_t addr, uint8_t value);

void    mt_key(mt_machine *m, uint8_t ascii);    /* frappe clavier ASCII */
bool    mt_irq(const mt_machine *m);             /* ligne IRQ : clavier, VIA, ACIA (actif = true) */
bool    mt_tick(mt_machine *m, int cycles);      /* avance le temps ; true si une NMI doit être émise */

/* Rendu 256x256, un octet par pixel (0 ou 1). */
void    mt_render(const mt_machine *m, uint8_t *pixels);
/* Ligne y (0-255) : 32 octets, bit 7 = pixel de gauche (utilisé par le firmware, ligne à ligne). */
void    mt_render_line(const mt_machine *m, int y, uint8_t *bytes);

#endif
