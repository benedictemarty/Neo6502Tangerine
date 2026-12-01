/* SPDX-License-Identifier: EUPL-1.2 */
#include "tape.h"

#include <string.h>

/* tp_tick est appelée à chaque cycle pendant la lecture ou l'enregistrement : en RAM sur le RP2040. */
#ifdef MT_PICO
#define TP_HOT __attribute__((section(".time_critical.tape")))
#else
#define TP_HOT
#endif

/* Recalcul complet de l'échantillon courant (position changée). */
static void locate(mt_tape *t)
{
    uint32_t div = TP_CLOCK_HZ << t->half;
    uint64_t at = t->play_cycles * t->read_rate;
    t->index = (uint32_t)(at / div);
    t->index_rem = (uint32_t)(at % div);
    t->index_cycles = (uint32_t)t->play_cycles;
}

void tp_init(mt_tape *t)
{
    memset(t, 0, sizeof *t);
    t->level = true;                    /* MAME : write_cb2(1) au reset */
}

void tp_insert(mt_tape *t, tp_read_fn read, void *ctx, uint32_t rate)
{
    t->read = read;
    t->read_ctx = ctx;
    t->read_rate = rate <= TP_RATE_MAX ? rate : 0;
    if (!t->read_rate) t->read = NULL;                  /* fréquence inutilisable : pas de bande */
    t->playing = t->ended = false;
    t->play_cycles = 0;
    t->poll_acc = 0;
    t->index = t->index_rem = t->index_cycles = 0;
}

void tp_play(mt_tape *t)
{
    if (t->read) t->playing = true;
}

void tp_set_half(mt_tape *t, bool half)
{
    if (half == t->half) return;
    t->play_cycles = half ? t->play_cycles * 2 : t->play_cycles / 2;   /* même point de la bande */
    t->half = half;
    locate(t);
}

void tp_record(mt_tape *t, tp_write_fn write, void *ctx, uint32_t rate)
{
    t->write = write;
    t->write_ctx = ctx;
    t->write_rate = rate;
    t->write_acc = 0;
}

TP_HOT bool tp_tick(mt_tape *t, bool out)
{
    if (t->write) {                                     /* sortie : un échantillon à chaque échéance */
        t->write_acc += t->write_rate;
        while (t->write_acc >= TP_CLOCK_HZ) {
            t->write_acc -= TP_CLOCK_HZ;
            t->write(t->write_ctx, out ? 32767 : -32767);
        }
    }
    if (!t->playing) return t->level;
    t->play_cycles++;
    t->poll_acc += TP_POLL_HZ;                          /* entrée : lue à 20 kHz, comme MAME */
    if (t->poll_acc < TP_CLOCK_HZ) return t->level;
    t->poll_acc -= TP_CLOCK_HZ;
    int16_t s;
    uint32_t div = TP_CLOCK_HZ << t->half;
    /* Au plus 38 cycles depuis la dernière lecture : le produit tient sur 32 bits (TP_RATE_MAX). */
    t->index_rem += ((uint32_t)t->play_cycles - t->index_cycles) * t->read_rate;
    t->index_cycles = (uint32_t)t->play_cycles;
    uint32_t step = t->index_rem / div;                 /* diviseur matériel du RP2040 */
    t->index += step;
    t->index_rem -= step * div;
    if (!t->read(t->read_ctx, t->index, &s)) {
        t->playing = false;
        t->ended = true;
        return t->level;
    }
    if (s < -TP_THRESHOLD) t->level = false;
    else if (s > TP_THRESHOLD) t->level = true;
    return t->level;
}
