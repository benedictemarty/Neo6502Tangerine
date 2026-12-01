/* SPDX-License-Identifier: EUPL-1.2 */
#ifdef MT_PICO
/* Fonctions de la puce appelées tous les 64 cycles depuis la boucle du bus : en RAM. */
#define CHIPS_HOT __attribute__((section(".time_critical.ay")))
#endif
#define CHIPS_IMPL
/* Fichier du socle repris tel quel (ADR 0004) : il définit un filtre DC (_ay38910psg_dcadjust) que
 * sa sortie entière n'utilise pas ; l'avertissement est neutralisé ici, sans modifier le socle. */
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wunused-function"
#include "bulldog.h"
#pragma GCC diagnostic pop

#ifdef MT_PICO
#define BD_HOT __attribute__((section(".time_critical.bulldog")))
#else
#define BD_HOT
#endif

void bd_init(bulldog *b, uint32_t sample_rate_q8, bd_sample_fn on_sample, void *user)
{
    for (int i = 0; i < 2; i++)
        ay38910psg_init(&b->ay[i], &(ay38910psg_desc_t){ .type = AY38910PSG_TYPE_8910, .magnitude = 1.0f });
    b->sample_rate_q8 = sample_rate_q8;
    b->on_sample = sample_rate_q8 ? on_sample : 0;
    b->sample_step = sample_rate_q8 ? 256u * BD_CLOCK_HZ / sample_rate_q8 : 0;
    b->user = user;
    bd_reset(b);
}

/* Cycles avant le prochain échantillon, juste après le précédent (sample_acc < sample_rate_q8) : le reste de
 * la division de 256 x 750 000 par la fréquence évite de diviser ici. */
BD_HOT static uint32_t next_sample(const bulldog *b)
{
    uint32_t n = b->sample_step;
    return b->sample_acc + n * b->sample_rate_q8 >= 256u * BD_CLOCK_HZ ? n : n + 1;
}

/* Intervalle suivant : jusqu'au prochain multiple de 64 cycles ou au prochain échantillon. */
BD_HOT static void plan(bulldog *b)
{
    uint32_t n = 64 - (b->ticks & 63);
    if (b->on_sample && b->to_sample < n) n = b->to_sample;
    b->span = b->wait = n;
}

void bd_reset(bulldog *b)
{
    ay38910psg_reset(&b->ay[0]);
    ay38910psg_reset(&b->ay[1]);
    b->ticks = 0;
    b->sample_acc = 0;
    b->to_sample = b->on_sample ? next_sample(b) : 0;
    plan(b);
}

BD_HOT uint8_t bd_read(bulldog *b, uint16_t addr)
{
    if (addr & 1)
        return ay38910psg_read(&b->ay[(addr >> 1) & 1]);
    return 0xFF;                                    /* registres d'adresse : non lisibles (MAME) */
}

BD_HOT void bd_write(bulldog *b, uint16_t addr, uint8_t value)
{
    ay38910psg_t *ay = &b->ay[(addr >> 1) & 1];
    if (addr & 1) ay38910psg_write(ay, value);
    else ay38910psg_latch_address(ay, value);
}

BD_HOT uint8_t bd_sample(const bulldog *b)
{
    return (uint8_t)((ay38910psg_sample_u8(&b->ay[0]) + ay38910psg_sample_u8(&b->ay[1])) >> 1);
}

/* Même cadence que l'Oric de reload (AY cadencé comme le processeur) : canaux tous les 64 cycles,
 * enveloppe tous les 128. */
BD_HOT void bd_event(bulldog *b)
{
    uint32_t done = b->span;
    b->ticks = (b->ticks + done) & 127;
    if ((b->ticks & 63) == 0) {
        ay38910psg_tick_channels(&b->ay[0]);
        ay38910psg_tick_channels(&b->ay[1]);
        if (b->ticks == 0) {
            ay38910psg_tick_envelope_generator(&b->ay[0]);
            ay38910psg_tick_envelope_generator(&b->ay[1]);
        }
    }
    if (b->on_sample) {
        b->to_sample -= done;
        if (b->to_sample == 0) {
            /* sample_acc = reste après l'échantillon : (cycles x fréquence) en trop sur 256 x 750 000. */
            uint32_t n = next_sample(b);
            b->sample_acc = b->sample_acc + n * b->sample_rate_q8 - 256u * BD_CLOCK_HZ;
            b->to_sample = next_sample(b);
            b->on_sample(bd_sample(b), b->user);
        }
    }
    plan(b);
}
