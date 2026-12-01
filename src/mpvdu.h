/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Colour VDU de Mousepacket Designs (MAME mpvdu.cpp) : 64 x 25 caractères Télétexte (SAA5050), 8 couleurs.
 *   $A000-$A7FF  2 Ko de RAM vidéo (inhibe la RAM système à ces adresses)
 *   $A7F0        MC6845 : lecture = statut (toujours 0 sur un MC6845), écriture = numéro de registre
 *   $A7F1        MC6845 : registre (seuls R14-R17 se relisent) ; répétés modulo 2 jusqu'à $A7FF
 * En $A7F0-$A7FF, la RAM vidéo reçoit aussi les écritures (MAME : les deux décodages sont actifs).
 */
#ifndef MPVDU_H
#define MPVDU_H

#include <stdbool.h>
#include <stdint.h>

#define MV_BASE     0xA000
#define MV_SIZE     0x0800
#define MV_CRTC     0xA7F0

typedef struct {
    uint8_t ram[MV_SIZE];
    uint8_t latch;              /* registre du MC6845 sélectionné */
    uint8_t reg[18];            /* R0-R17 (valeurs masquées comme le MC6845) */
} mpvdu;

void    mv_init(mpvdu *v);
static inline bool mv_owns(uint16_t addr)            /* $A000-$A7FF */
{
    return (addr & 0xF800) == MV_BASE;
}
uint8_t mv_read(const mpvdu *v, uint16_t addr);      /* sans effet de bord */
void    mv_write(mpvdu *v, uint16_t addr, uint8_t value);
/* En ligne : appelées par le rendu (cœur 1 du RP2040, qui ne doit rien exécuter en flash). */
static inline uint16_t mv_start(const mpvdu *v) { return (uint16_t)((v->reg[12] << 8) | v->reg[13]); }   /* R12-R13 */
static inline uint16_t mv_cursor(const mpvdu *v) { return (uint16_t)((v->reg[14] << 8) | v->reg[15]); }  /* R14-R15 */

#endif
