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
    b->on_sample = on_sample;
    b->user = user;
    bd_reset(b);
}

void bd_reset(bulldog *b)
{
    ay38910psg_reset(&b->ay[0]);
    ay38910psg_reset(&b->ay[1]);
    b->ticks = 0;
    b->sample_acc = 0;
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
BD_HOT void bd_tick(bulldog *b)
{
    b->ticks = (b->ticks + 1) & 127;
    if ((b->ticks & 63) == 0) {
        ay38910psg_tick_channels(&b->ay[0]);
        ay38910psg_tick_channels(&b->ay[1]);
        if (b->ticks == 0) {
            ay38910psg_tick_envelope_generator(&b->ay[0]);
            ay38910psg_tick_envelope_generator(&b->ay[1]);
        }
    }
    if (b->on_sample) {
        b->sample_acc += b->sample_rate_q8;
        if (b->sample_acc >= 256u * BD_CLOCK_HZ) {
            b->sample_acc -= 256u * BD_CLOCK_HZ;
            b->on_sample(bd_sample(b), b->user);
        }
    }
}
