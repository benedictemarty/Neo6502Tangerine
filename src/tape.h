/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Cassette de TANEX (MAME tanex.cpp) : sortie = PB7 de la VIA n° 1 (carré du Timer 1, ±1), entrée = CB2 de
 * la même VIA, échantillonnée à 20 kHz avec un seuil à ±0,07 de la pleine échelle (hystérésis). Les moteurs
 * (PB5, PB6) ne sont pas suivis, comme dans MAME : la bande défile dès son départ (tp_play).
 * Échantillons fournis et reçus par rappels (fichier WAV sur PC, flux sur la carte).
 */
#ifndef TAPE_H
#define TAPE_H

#include <stdbool.h>
#include <stdint.h>

#define TP_CLOCK_HZ    750000u
#define TP_POLL_HZ     20000u          /* MAME : TIMER read_cassette */
#define TP_THRESHOLD   2294            /* 0,07 x 32767 */
#define TP_RATE_MAX    1000000u        /* échantillons par seconde acceptés en lecture */

/* Échantillon `index` de la bande (-32768..32767) ; false : fin de bande. */
typedef bool (*tp_read_fn)(void *ctx, uint32_t index, int16_t *sample);
typedef void (*tp_write_fn)(void *ctx, int16_t sample);

typedef struct {
    /* Lecture */
    tp_read_fn  read;
    void       *read_ctx;
    uint32_t    read_rate;
    bool        playing, ended;
    uint64_t    play_cycles;        /* cycles depuis le départ de la bande */
    /* Échantillon courant tenu à jour sans division de 64 bits (trop lente à 20 kHz sur le RP2040) :
     * index x (TP_CLOCK_HZ << half) + index_rem = index_cycles x read_rate. */
    uint32_t    index, index_rem, index_cycles;
    uint32_t    poll_acc;
    bool        level;              /* dernier niveau envoyé sur CB2 */
    bool        half;               /* lecture à demi-vitesse (tp_set_half) */
    /* Enregistrement */
    tp_write_fn write;
    void       *write_ctx;
    uint32_t    write_rate;
    uint32_t    write_acc;
} mt_tape;

void tp_init(mt_tape *t);
void tp_insert(mt_tape *t, tp_read_fn read, void *ctx, uint32_t rate);   /* bande à lire, à l'arrêt */
void tp_play(mt_tape *t);                                                 /* départ du défilement */
/* Demi-vitesse : bande enregistrée par un Microtan à 1,5 MHz, lue ici à 750 kHz. Réglage gardé d'une bande à
 * l'autre ; en cours de lecture, la position sur la bande est conservée. L'enregistrement n'est pas concerné. */
void tp_set_half(mt_tape *t, bool half);
void tp_record(mt_tape *t, tp_write_fn write, void *ctx, uint32_t rate); /* enregistre la sortie */
/* Un cycle : `out` = niveau de PB7 ; renvoie le niveau de l'entrée (CB2). */
bool tp_tick(mt_tape *t, bool out);

#endif
