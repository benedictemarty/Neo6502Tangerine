/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Microtan 65 sur Olimex Neo6502 : le W65C02S réel exécute TANBUG, le RP2040 joue la carte.
 *   core0 : bus 6502 en bit-bang, cadencé à 750 kHz par lots de 20 ms ; clavier USB.
 *   core1 : DVI 800x480 à 60 Hz ; image 256x256 agrandie x3 horizontalement, x1,875 verticalement
 *           (plus proche voisin : chaque ligne Microtan affichée une ou deux fois).
 * Symboles lus par la co-simulation Phosphoneo (cosim_bb) : state, diag_layout, kbd_raw_key_down.
 */
#include <stddef.h>
#include <stdio.h>
#include <string.h>

#include "hardware/clocks.h"
#include "hardware/structs/bus_ctrl.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "tusb.h"

#include "common_dvi_pin_configs.h"
#include "dvi.h"
#include "dvi_serialiser.h"
#include "tmds_encode.h"

#include "bus.h"
#include "microtan.h"
#include "mt_roms.h"
#include "scale.h"

#ifndef MT_RAM_SIZE
#define MT_RAM_SIZE 0x400
#endif
/* MT_TANEX : carte TANEX (ROM mt_tanex_rom de mt_roms.h, RAM jusqu'à $1FFF, deux VIA, ACIA). */
#define MT_CLOCK_HZ       750000u               /* 6 MHz / 8, comme MAME */
#define BATCH_US          20000u
#define BATCH_CYCLES      (MT_CLOCK_HZ / 1000000u * BATCH_US + (MT_CLOCK_HZ % 1000000u) * BATCH_US / 1000000u)
#define RESET_CYCLES      16

#define FRAME_WIDTH       800
#define FRAME_HEIGHT      480
#define DVI_TIMING        dvi_timing_800x480p_60hz

typedef struct {
    mt_machine mt;
} state_t;

state_t state;
/* Pour les outils hôte : offset de la RAM 6502 dans state, taille de la machine. */
volatile uint32_t diag_layout[2] = { offsetof(state_t, mt) + offsetof(mt_machine, mem), sizeof(mt_machine) };

/* ---- Clavier : file de touches, délivrées une à une quand TANBUG a acquitté la précédente ---- */

static volatile uint8_t key_fifo[16];
static volatile uint32_t key_head, key_tail;

void kbd_raw_key_down(int code)
{
    if (code < 0 || code > 0x7F || key_tail - key_head >= sizeof key_fifo) return;
    key_fifo[key_tail % sizeof key_fifo] = (uint8_t)code;
    key_tail++;
}

void kbd_raw_key_up(int code) { (void)code; }

static void key_service(void)
{
    if (key_head != key_tail && !state.mt.kbd_int) {
        mt_key(&state.mt, key_fifo[key_head % sizeof key_fifo]);
        key_head++;
    }
}

/* ---- core1 : vidéo ---- */

struct dvi_inst dvi0;
static uint32_t __not_in_flash("video") expand[256];     /* octet -> pixels agrandis (scale.c) */
static uint8_t __not_in_flash("video") line_of[FRAME_HEIGHT];   /* ligne affichée -> ligne Microtan */
static uint32_t __not_in_flash("video") pixels[FRAME_WIDTH / 32];

static void video_tables(void)
{
    sc_init(expand);
    for (int d = 0; d < FRAME_HEIGHT; d++)
        line_of[d] = (uint8_t)sc_source_line(d, FRAME_HEIGHT);
}

static void __not_in_flash_func(render_line)(int d, uint32_t *tmdsbuf)
{
    uint8_t bytes[MT_COLS];
    mt_render_line(&state.mt, line_of[d], bytes);
    sc_line(expand, bytes, pixels, FRAME_WIDTH);
    tmds_encode_1bpp(pixels, tmdsbuf, FRAME_WIDTH);
}

static void __not_in_flash_func(core1_main)(void)
{
    dvi_register_irqs_this_core(&dvi0, DMA_IRQ_0);
    dvi_start(&dvi0);
    for (;;) {
        for (int d = 0; d < FRAME_HEIGHT; d++) {
            uint32_t *tmdsbuf;
            queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
            render_line(d, tmdsbuf);
            queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
        }
    }
}

/* ---- core0 : bus ---- */

static bool irq_out, nmi_out;
static int nmi_hold;

static void __no_inline_not_in_flash_func(run_cycles)(uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        bool rnw;
        uint16_t addr = bus_tick(&rnw);
        if (rnw)
            bus_put_data(mt_read(&state.mt, addr));
        else
            mt_write(&state.mt, addr, bus_get_data());
        if (mt_tick(&state.mt, 1))             /* après l'accès, comme mt_host et MAME ; NMI de $BFF1 : 2 cycles */
            nmi_hold = 2;

        bool irq = mt_irq(&state.mt);
        if (irq != irq_out) { irq_out = irq; bus_set_irq(irq); }
        bool nmi = nmi_hold > 0;
        if (nmi) nmi_hold--;
        if (nmi != nmi_out) { nmi_out = nmi; bus_set_nmi(nmi); }
    }
}

/* Reset du 65C02 : RESB bas pendant quelques cycles d'horloge, bus servi sans effet de bord. */
static void cpu_reset(void)
{
    for (int i = 0; i < RESET_CYCLES; i++) {
        bool rnw;
        uint16_t addr = bus_tick(&rnw);
        if (rnw) bus_put_data(mt_peek(&state.mt, addr));
        else (void)bus_get_data();
    }
    bus_release_reset();
}

int main(void)
{
    vreg_set_voltage(VREG_VOLTAGE_1_20);
    sleep_ms(10);
    set_sys_clock_khz(DVI_TIMING.bit_clk_khz, true);
    stdio_init_all();
    tusb_init();

    (void)diag_layout[0];                       /* conservé par l'éditeur de liens pour les outils hôte */
    mt_init(&state.mt, mt_rom, mt_charset, MT_RAM_SIZE);
#ifdef MT_TANEX
    mt_enable_tanex(&state.mt, mt_tanex_rom);
#endif
    video_tables();

    dvi0.timing = &DVI_TIMING;
    dvi0.ser_cfg = DVI_DEFAULT_SERIAL_CONFIG;
    dvi_init(&dvi0, spin_lock_claim_unused(true), spin_lock_claim_unused(true));
    hw_set_bits(&bus_ctrl_hw->priority, BUSCTRL_BUS_PRIORITY_PROC1_BITS);
    multicore_launch_core1(core1_main);

    printf("Microtan 65 sur Neo6502 : RAM %u octets, %u Hz%s\n", (unsigned)state.mt.ram_size, (unsigned)MT_CLOCK_HZ,
           state.mt.tanex ? ", TANEX" : "");
    bus_init();
    cpu_reset();

    uint32_t deadline = time_us_32();
    for (;;) {
        run_cycles(BATCH_CYCLES);
        tuh_task();
        key_service();
        /* Échéances absolues : un lot en retard est rattrapé ; au-delà de 5 lots, on repart de maintenant. */
        deadline += BATCH_US;
        int32_t ahead = (int32_t)(deadline - time_us_32());
        if (ahead > 0) sleep_us((uint64_t)ahead);
        else if (ahead < -5 * (int32_t)BATCH_US) deadline = time_us_32();
    }
}
