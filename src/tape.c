/* SPDX-License-Identifier: EUPL-1.2 */
#include "tape.h"

#include <string.h>

void tp_init(mt_tape *t)
{
    memset(t, 0, sizeof *t);
    t->level = true;                    /* MAME : write_cb2(1) au reset */
}

void tp_insert(mt_tape *t, tp_read_fn read, void *ctx, uint32_t rate)
{
    t->read = read;
    t->read_ctx = ctx;
    t->read_rate = rate;
    t->playing = t->ended = false;
    t->play_cycles = 0;
    t->poll_acc = 0;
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
}

void tp_record(mt_tape *t, tp_write_fn write, void *ctx, uint32_t rate)
{
    t->write = write;
    t->write_ctx = ctx;
    t->write_rate = rate;
    t->write_acc = 0;
}

bool tp_tick(mt_tape *t, bool out)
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
    uint32_t index = (uint32_t)(t->play_cycles * t->read_rate / (TP_CLOCK_HZ << t->half));
    if (!t->read(t->read_ctx, index, &s)) {
        t->playing = false;
        t->ended = true;
        return t->level;
    }
    if (s < -TP_THRESHOLD) t->level = false;
    else if (s > TP_THRESHOLD) t->level = true;
    return t->level;
}
