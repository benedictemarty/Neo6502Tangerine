/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Carte son Bulldog (MAME bullsnd.cpp) : deux AY-3-8910 à 6 MHz / 8 = 750 kHz (horloge du 6502).
 *   $BC00 adresse AY n° 1, $BC01 donnée AY n° 1, $BC02 adresse AY n° 2, $BC03 donnée AY n° 2.
 * Puce AY : ay38910psg.h du socle Neo6502 (reload-emulator, zlib), extraite par scripts/fetch_socle.sh.
 * Sortie : les deux puces à parts égales (MAME : 0,5 chacune), un échantillon 8 bits non signé à la
 * fréquence demandée, par horloge fractionnaire (règle 8 de la stratégie commune).
 */
#ifndef BULLDOG_H
#define BULLDOG_H

#include <stdbool.h>
#include <stdint.h>

#include "ay38910psg.h"

#define BD_CLOCK_HZ 750000u

typedef void (*bd_sample_fn)(uint8_t sample, void *user);

typedef struct {
    ay38910psg_t ay[2];
    /* Les cycles sans événement sont seulement décomptés : bd_event() agit aux autres (canaux, enveloppe,
     * échantillon), puis calcule le suivant. */
    uint32_t     wait;              /* cycles avant le prochain événement */
    uint32_t     span;              /* longueur de l'intervalle en cours */
    uint32_t     to_sample;         /* cycles avant le prochain échantillon, à partir du début de l'intervalle */
    uint32_t     sample_step;       /* partie entière du nombre de cycles par échantillon */
    uint32_t     ticks;             /* cycles depuis le dernier multiple de 128, au début de l'intervalle */
    uint32_t     sample_acc;
    uint32_t     sample_rate_q8;    /* échantillons par seconde, en 1/256 */
    bd_sample_fn on_sample;
    void        *user;
} bulldog;

void    bd_init(bulldog *b, uint32_t sample_rate_q8, bd_sample_fn on_sample, void *user);
void    bd_reset(bulldog *b);
uint8_t bd_read(bulldog *b, uint16_t addr);        /* $BC00-$BC03 */
void    bd_write(bulldog *b, uint16_t addr, uint8_t value);
void    bd_event(bulldog *b);                      /* fin d'un intervalle : appelée par bd_tick */
/* Un cycle de 750 kHz. */
static inline __attribute__((always_inline)) void bd_tick(bulldog *b)
{
    if (--b->wait == 0) bd_event(b);
}
uint8_t bd_sample(const bulldog *b);               /* sortie courante 0-255 */

#endif
