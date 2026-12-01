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
#define MT_FAST_END      0xA000      /* au-delà, des cartes recouvrent la RAM (Colour VDU, TANDOS, son) */

/* Fonctions du chemin de chaque cycle : toujours développées chez l'appelant (en RAM sur le RP2040). */
#define MT_INLINE static inline __attribute__((always_inline))

typedef struct {
    /* Champs lus à chaque cycle en tête : le Cortex-M0+ n'adresse directement que les premiers octets d'une
     * structure (31 pour un octet, 124 pour un mot) ; derrière les 64 Ko de RAM, chaque accès demandait de
     * calculer l'adresse. */
    bool     tanex;                 /* carte TANEX présente */
    bool     sound;                 /* carte son Bulldog présente */
    bool     kbd_int;               /* drapeau d'interruption clavier (ligne IRQ) */
    bool     chunky;                /* mode chunky courant */
    bool     tanram;                /* carte TANRAM : RAM $2000-$BBFF */
    bool     colour_vdu;            /* Colour VDU de Mousepacket présente ($A000-$A7FF) */
    bool     kbd_absent;            /* pas de clavier : $BFF3 lit $7F (connecteur vide de MAME) */
    uint8_t  kbd_ascii;
    uint8_t  keypad_col;
    uint8_t  acia_command, acia_control;
    uint32_t ram_size;
    uint32_t ram_fast;              /* RAM sans recouvrement depuis $0000 : accès par le chemin court */
    const uint8_t *boot_code;       /* amorce d'instantané active (voir plus bas), NULL sinon */
    int      nmi_countdown;         /* < 0 : aucune NMI en attente */
    mt_tape *tape;                  /* cassette de TANEX (fournie par l'appelant), NULL : aucune */
    tandos  *disk;                  /* carte TANDOS (fournie par l'appelant), NULL : absente */
    via6522_t via[2];               /* VIA n° 1 ($BFC0), n° 2 ($BFE0) */
    bulldog  snd;
    /* Amorce de démarrage d'un instantané sur un vrai 6502 (voir snapshot.h) : vecteur de reset servi,
     * code servi en lecture seule, octet de pile restauré quand le 6502 atteint exit_pc. */
    int32_t  boot_vector;           /* < 0 : vecteur de la ROM */
    uint16_t boot_base, boot_len;
    int32_t  boot_exit;             /* adresse dont la lecture termine l'amorce ; < 0 : inactive */
    int32_t  boot_jump;             /* dernier octet du JMP de l'amorce, à lire avant de guetter boot_exit */
    uint16_t boot_restore_addr;
    uint8_t  boot_restore_val;
    uint8_t  mem[0x10000];          /* RAM (seule la zone < ram_size est utilisée) */
    uint8_t  rom[MT_ROM_SIZE];
    uint8_t  charset[MT_CHARSET_SIZE];
    uint8_t  chunky_cell[MT_VRAM_SIZE]; /* mode chunky mémorisé à l'écriture de chaque cellule */
    uint8_t  tanex_rom[MT_TANEX_ROM_SIZE];
    mpvdu    cvdu;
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

uint8_t mt_peek(const mt_machine *m, uint16_t addr); /* lecture sans effet de bord */
/* Accès hors du chemin court (E/S, cartes, amorce) : appeler mt_read et mt_write. */
uint8_t mt_read_io(mt_machine *m, uint16_t addr);
void    mt_write_io(mt_machine *m, uint16_t addr, uint8_t value);

/* Lecture par le 6502, avec effets de bord. */
MT_INLINE uint8_t mt_read(mt_machine *m, uint16_t addr)
{
    if (!m->boot_code) {                    /* RAM et ROM : la quasi-totalité des accès */
        if (addr < m->ram_fast)
            return m->mem[addr];
        if (addr >= MT_TANEX_ROM_BASE) {
            if (addr >= MT_ROM_BASE)
                return m->rom[addr - MT_ROM_BASE];
            if (m->tanex)
                return m->tanex_rom[addr - MT_TANEX_ROM_BASE];
        }
    }
    return mt_read_io(m, addr);
}

MT_INLINE void mt_write(mt_machine *m, uint16_t addr, uint8_t value)
{
    if (addr < m->ram_fast) {
        m->mem[addr] = value;
        if ((uint32_t)(addr - MT_VRAM_BASE) < MT_VRAM_SIZE)
            m->chunky_cell[addr - MT_VRAM_BASE] = m->chunky;
        return;
    }
    mt_write_io(m, addr, value);
}

void    mt_key(mt_machine *m, uint8_t ascii);    /* frappe clavier ASCII */

/* Ligne IRQ : clavier, VIA, TANDOS (actif = true). */
MT_INLINE bool mt_irq(const mt_machine *m)
{
    return m->kbd_int || (m->tanex && (m->via[0].irq_line || m->via[1].irq_line)) ||
           (m->disk && td_irq(m->disk));
}

/* Un cycle du 6502 pour les circuits ; true si une NMI doit être émise. */
MT_INLINE bool mt_cycle(mt_machine *m)
{
    if (m->tanex) {
        via_tick(&m->via[0]);
        via_tick(&m->via[1]);
        mt_tape *t = m->tape;
        if (t) {                                /* cassette : PB7 -> bande, bande -> CB2 */
            bool in = t->playing || t->write ? tp_tick(t, via_get_pb7(&m->via[0])) : t->level;
            if (in != m->via[0].cb2_in) via_set_cb2_input(&m->via[0], in);
        }
    }
    if (m->sound)
        bd_tick(&m->snd);
    if (m->disk)
        td_tick(m->disk);
    if (m->nmi_countdown < 0 || --m->nmi_countdown > 0)
        return false;
    m->nmi_countdown = -1;
    return true;
}

bool    mt_tick(mt_machine *m, int cycles);      /* avance de `cycles` cycles ; true si une NMI est due */

/* Rendu 256x256, un octet par pixel (0 ou 1). */
void    mt_render(const mt_machine *m, uint8_t *pixels);
/* Ligne y (0-255) : 32 octets, bit 7 = pixel de gauche (utilisé par le firmware, ligne à ligne). */
void    mt_render_line(const mt_machine *m, int y, uint8_t *bytes);

#endif
