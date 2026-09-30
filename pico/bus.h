/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Bus du W65C02S piloté en bit-bang par le RP2040 (Olimex Neo6502).
 *
 * Protocole repris de wdc65C02cpu.h (Andre Weissflog, licence zlib, tel qu'utilisé par
 * reload-emulator et neo6502-firmware), réécrit ici :
 *   PHI2 bas ; adresse lue en deux temps (OE1# bas : A0-A7, OE2# bas : A8-A15) ; RW lu ; PHI2 haut ;
 *   phase donnée : OE3# bas, le RP2040 pilote D0-D7 (lecture du 65C02) ou les lit (écriture).
 *
 * Lecture : la donnée reste pilotée (OE3# bas) jusqu'à la descente de PHI2 au cycle suivant, où le
 * 65C02 la mémorise. Une impulsion brève la laissait sur la seule capacité du bus, qui fuit pendant
 * les pauses PHI2 haut entre deux lots (panne vue sur carte par Neo6502TeleStrat ; correctif de
 * reload-emulator, wdc65C02cpu.h ; règle 6 de ~/reload-emulator/docs/STRATEGIE-NEO6502.md).
 */
#ifndef BUS_H
#define BUS_H

#include <stdbool.h>
#include <stdint.h>

#include "hardware/gpio.h"
#include "pico/stdlib.h"

#define BUS_DATA_MASK 0xFFu
#define PIN_OE1       8
#define PIN_OE2       9
#define PIN_OE3       10
#define PIN_RW        11
#define PIN_CLOCK     21
#define PIN_IRQ       25
#define PIN_RESET     26
#define PIN_NMI       27

#define BUS_SETTLE() __asm volatile("nop\n nop\n nop\n nop\n nop\n nop\n")

static inline void bus_init(void)
{
    gpio_init_mask(BUS_DATA_MASK);
    const uint out_pins[] = { PIN_OE1, PIN_OE2, PIN_OE3, PIN_CLOCK, PIN_IRQ, PIN_RESET, PIN_NMI };
    for (unsigned i = 0; i < sizeof out_pins / sizeof out_pins[0]; i++) {
        gpio_init(out_pins[i]);
        gpio_set_dir(out_pins[i], GPIO_OUT);
        gpio_put(out_pins[i], 1);
    }
    gpio_put(PIN_RESET, 0);                 /* 65C02 maintenu en reset jusqu'à bus_release_reset() */
    gpio_init(PIN_RW);
    gpio_set_dir(PIN_RW, GPIO_IN);
}

static inline void bus_release_reset(void) { gpio_put(PIN_RESET, 1); }
static inline void bus_hold_reset(void)    { gpio_put(PIN_RESET, 0); }

/* Début de cycle : adresse et sens (true = lecture par le 65C02). */
static inline uint16_t bus_tick(bool *rnw)
{
    gpio_put(PIN_CLOCK, 0);
    gpio_put(PIN_OE3, 1);                   /* fin de la donnée d'une lecture, après la descente de PHI2 */
    gpio_set_dir_masked(BUS_DATA_MASK, 0);
    gpio_put(PIN_OE1, 0);
    BUS_SETTLE();
    uint16_t addr = (uint16_t)(gpio_get_all() & 0xFFu);
    gpio_put(PIN_OE1, 1);
    gpio_put(PIN_OE2, 0);
    BUS_SETTLE();
    addr |= (uint16_t)((gpio_get_all() & 0xFFu) << 8);
    gpio_put(PIN_OE2, 1);
    *rnw = gpio_get(PIN_RW);
    gpio_put(PIN_CLOCK, 1);
    return addr;
}

/* Phase donnée d'une lecture : le RP2040 présente l'octet et le tient jusqu'au prochain bus_tick. */
static inline void bus_put_data(uint8_t data)
{
    gpio_set_dir_masked(BUS_DATA_MASK, BUS_DATA_MASK);
    gpio_put_masked(BUS_DATA_MASK, data);
    gpio_put(PIN_OE3, 0);
}

/* Phase donnée d'une écriture : le RP2040 lit l'octet. */
static inline uint8_t bus_get_data(void)
{
    gpio_set_dir_masked(BUS_DATA_MASK, 0);
    gpio_put(PIN_OE3, 0);
    BUS_SETTLE();
    uint8_t data = (uint8_t)(gpio_get_all() & 0xFFu);
    gpio_put(PIN_OE3, 1);
    return data;
}

static inline void bus_set_irq(bool active) { gpio_put(PIN_IRQ, !active); }
static inline void bus_set_nmi(bool active) { gpio_put(PIN_NMI, !active); }

#endif
