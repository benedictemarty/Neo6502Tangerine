/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * VIA 6522, avancée cycle par cycle (horloge φ2 du 6502).
 * Synchronisation des timers alignée sur MAME (6522via.cpp, IFR_DELAY = 3) : l'interruption tombe
 * N + 3 cycles après l'écriture du compteur ; en roue libre, toutes les N + 3 cycles.
 * Non modélisés : registre à décalage (lecture/écriture seulement), comptage d'impulsions PB6,
 * poignées de main CA2/CB2 (seuls les modes manuels de sortie le sont).
 */
#ifndef VIA6522_H
#define VIA6522_H

#include <stdbool.h>
#include <stdint.h>

enum {
    VIA_ORB, VIA_ORA, VIA_DDRB, VIA_DDRA, VIA_T1CL, VIA_T1CH, VIA_T1LL, VIA_T1LH,
    VIA_T2CL, VIA_T2CH, VIA_SR, VIA_ACR, VIA_PCR, VIA_IFR, VIA_IER, VIA_ORA_NH
};

#define VIA_INT_CA2 0x01
#define VIA_INT_CA1 0x02
#define VIA_INT_SR  0x04
#define VIA_INT_CB2 0x08
#define VIA_INT_CB1 0x10
#define VIA_INT_T2  0x20
#define VIA_INT_T1  0x40

typedef struct {
    uint8_t  orb, ora, ddrb, ddra, acr, pcr, ifr, ier, sr;
    uint8_t  t1ll, t1lh, t2ll, t2lh;
    bool     t1_active, t2_active, pb7;
    uint32_t t1_left, t2_left;      /* cycles avant l'interruption (actif) */
    uint16_t t1_free, t2_free;      /* valeur du compteur une fois le timer inactif */
    uint8_t  in_a, in_b;            /* niveaux imposés de l'extérieur sur les broches */
    bool     ca1, ca2, cb1, cb2;    /* niveaux des lignes de contrôle en entrée */
} via6522;

void    via_init(via6522 *v);       /* mise sous tension (latches de MAME) puis reset */
void    via_reset(via6522 *v);
uint8_t via_read(via6522 *v, uint8_t reg);          /* accès CPU, avec effets de bord */
uint8_t via_peek(const via6522 *v, uint8_t reg);    /* sans effet de bord */
void    via_write(via6522 *v, uint8_t reg, uint8_t value);
void    via_tick(via6522 *v);                        /* un cycle φ2 */
bool    via_irq(const via6522 *v);
uint8_t via_port_b(const via6522 *v);                /* niveaux de sortie du port B (PB7 compris) */
uint8_t via_port_a(const via6522 *v);
void    via_set_ca1(via6522 *v, bool level);
void    via_set_cb1(via6522 *v, bool level);
void    via_set_cb2(via6522 *v, bool level);

#endif
