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
#include "hardware/structs/systick.h"
#include "hardware/vreg.h"
#include "pico/multicore.h"
#include "pico/stdlib.h"
#include "tusb.h"

#include "common_dvi_pin_configs.h"
#include "dvi.h"
#include "dvi_serialiser.h"
#include "tmds_encode.h"

#include "bus.h"
#ifdef MT_SOUND
#include "audio.h"
#endif
#include "microtan.h"
#include "mt_games.h"
#include "mt_roms.h"
#include "scale.h"
#include "snapshot.h"
#include "hid_keys.h"
#include "teletext.h"

#ifndef MT_RAM_SIZE
#define MT_RAM_SIZE 0x400
#endif
/* MT_TANEX : carte TANEX (ROM mt_tanex_rom de mt_roms.h, RAM jusqu'à $1FFF, deux VIA, ACIA). */
#define MT_CLOCK_HZ       750000u               /* 6 MHz / 8, comme MAME */
#define BATCH_US          20000u
#define BATCH_CYCLES      (MT_CLOCK_HZ / 1000000u * BATCH_US + (MT_CLOCK_HZ % 1000000u) * BATCH_US / 1000000u)
#define RESET_CYCLES      16

/* 960 x 544 à 60 Hz (372 MHz, 1,30 V : mode du Telestrat, validé sur la carte et l'écran de bmarty). PicoDVI
 * répète chaque tampon deux fois (DVI_VERTICAL_REPEAT = 2) : 272 tampons par image, ~59 µs chacun.
 * Écran de base : 256 lignes doublées (×2 exact) ; Colour VDU : 768 x 500 -> 250 tampons (lignes paires du
 * Télétexte, chaque ligne doublée). Couleur en trois plans 1 bpp (règle 1 de la stratégie commune). */
#define FRAME_WIDTH       960
#define FRAME_HEIGHT      544
#define BUF_LINES         (FRAME_HEIGHT / 2)
#define DVI_TIMING        dvi_timing_960x544p_60hz
#define VREG_VSEL         VREG_VOLTAGE_1_30

typedef struct {
    mt_machine mt;
} state_t;

state_t state;
volatile bool show_vdu;                         /* écran affiché : Colour VDU (F2) ou écran de base */
/* Pour les outils hôte : offset de la RAM 6502 dans state, taille de la machine. */
volatile uint32_t diag_layout[2] = { offsetof(state_t, mt) + offsetof(mt_machine, mem), sizeof(mt_machine) };

/* ---- Clavier : file de touches, délivrées une à une quand TANBUG a acquitté la précédente ---- */

static volatile uint8_t key_fifo[16];
static volatile uint32_t key_head, key_tail;

/* ---- Menu des jeux (F1) et reset (F12) : demandes posées par les rappels clavier, servies entre deux lots ---- */

static volatile bool req_menu, req_reset, req_leave;
static volatile int req_game = -1;
static bool menu_open;                          /* 6502 tenu en reset pendant le menu */
static uint8_t boot_stub[MT_BOOT_LEN];

bool hid_raw_key_down(uint8_t keycode)
{
    if (keycode == HK_F1)  { if (menu_open) req_leave = true; else req_menu = true; return true; }
    if (keycode == HK_F12) { req_reset = true; return true; }
    if (keycode == HK_F2 && state.mt.colour_vdu) { show_vdu = !show_vdu; return true; }
    if (menu_open && keycode == HK_ESC) { req_leave = true; return true; }
    return false;
}

void hid_raw_key_up(uint8_t keycode) { (void)keycode; }

void kbd_raw_key_down(int code)
{
    if (menu_open) {                            /* A, B, C… : jeu choisi */
        int i = (code & 0x5F) - 'A';
        if (i >= 0 && i < MT_GAME_COUNT) req_game = i;
        return;
    }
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

#ifdef MT_SOUND
static void __not_in_flash_func(sound_sample)(uint8_t sample, void *user)
{
    (void)user;
    audio_push_sample(sample);
}
#endif

/* ---- core1 : vidéo ---- */

struct dvi_inst dvi0;
static uint32_t __not_in_flash("video") expand[256];     /* octet -> pixels agrandis (scale.c) */
static uint32_t __not_in_flash("video") planes[3][FRAME_WIDTH / 32];   /* rouge, vert, bleu */
static bool __not_in_flash("video") tt_bottom[TT_ROWS];
static unsigned tt_frame;

static void video_tables(void)
{
    sc_init(expand);
    tt_init();
}

/* TMDS : voie 0 bleu, 1 vert, 2 rouge. */
static inline void __not_in_flash_func(encode_planes)(uint32_t *tmdsbuf, uint32_t *r, uint32_t *g, uint32_t *b)
{
    tmds_encode_1bpp(b, tmdsbuf, FRAME_WIDTH);
    tmds_encode_1bpp(g, tmdsbuf + FRAME_WIDTH / DVI_SYMBOLS_PER_WORD, FRAME_WIDTH);
    tmds_encode_1bpp(r, tmdsbuf + 2 * FRAME_WIDTH / DVI_SYMBOLS_PER_WORD, FRAME_WIDTH);
}

/* Le cœur 1 ne doit exécuter aucun code en flash (rendu, IRQ DMA) : quand le cœur 0 sollicite la flash
 * (USB, jeux), un accès XIP s'allonge et la ligne n'est pas prête à temps (trait rouge de PicoDVI). */
static void __not_in_flash_func(render_line)(int d, uint32_t *tmdsbuf)
{
    static volatile uint32_t zero;
    if (show_vdu && state.mt.colour_vdu) {
        int y = d - (BUF_LINES - TT_H / 2) / 2;         /* 250 lignes centrées */
        if (y >= 0 && y < TT_H / 2) {
            tt_render_planes(&state.mt.cvdu, tt_bottom, 2 * y, tt_frame, FRAME_WIDTH, planes[0], planes[1], planes[2]);
            encode_planes(tmdsbuf, planes[0], planes[1], planes[2]);
            return;
        }
    } else {
        int y = d - (BUF_LINES - MT_SCREEN_H) / 2;      /* 256 lignes centrées */
        if (y >= 0 && y < MT_SCREEN_H) {
            uint8_t bytes[MT_COLS];
            mt_render_line(&state.mt, y, bytes);
            sc_line(expand, bytes, planes[0], FRAME_WIDTH);
            encode_planes(tmdsbuf, planes[0], planes[0], planes[0]);   /* blanc */
            return;
        }
    }
    for (int i = 0; i < FRAME_WIDTH / 32; i++) planes[0][i] = zero;   /* bordure noire */
    encode_planes(tmdsbuf, planes[0], planes[0], planes[0]);
}

/* Mesures du cœur 1, lues par la sonde (tools/carte.py video) : durée maximale du rendu d'une ligne
 * (cycles SysTick du cœur 1), images rendues, lignes où PicoDVI avait émis une ligne rouge (retard). */
volatile uint32_t diag_line_max, diag_frames, diag_late;

#define AUDIO_RATE 22050

static void __not_in_flash_func(core1_main)(void)
{
    systick_hw->rvr = 0x00FFFFFF;
    systick_hw->csr = 0x5;                      /* horloge processeur, sans interruption */
    dvi_register_irqs_this_core(&dvi0, DMA_IRQ_0);
    dvi_start(&dvi0);
    uint32_t late_prev = 0;
    for (;;) {
        if (state.mt.colour_vdu) {                      /* une fois par image : doubles hauteurs, clignotement */
            tt_frame_rows(&state.mt.cvdu, tt_bottom);
            tt_frame++;
        }
        for (int d = 0; d < BUF_LINES; d++) {
            uint32_t *tmdsbuf;
            queue_remove_blocking_u32(&dvi0.q_tmds_free, &tmdsbuf);
            uint32_t t0 = systick_hw->cvr;
            render_line(d, tmdsbuf);
            uint32_t dt = (t0 - systick_hw->cvr) & 0x00FFFFFF;
            if (dt > diag_line_max) diag_line_max = dt;
            queue_add_blocking_u32(&dvi0.q_tmds_valid, &tmdsbuf);
            /* Total cumulé des lignes rouges : somme des hausses du compteur de PicoDVI (il redescend quand
             * le retard est rattrapé). Mesure commune des projets Neo6502 (STRATEGIE, section 3 bis). */
            uint32_t late = dvi0.late_scanline_ctr;
            if (late > late_prev) diag_late += late - late_prev;
            late_prev = late;
        }
        diag_frames++;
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

/* Cycles 6502 avec RESB bas : bus servi sans effet de bord (le 65C02 ne fait rien). */
static void __not_in_flash_func(held_cycles)(uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        bool rnw;
        uint16_t addr = bus_tick(&rnw);
        if (rnw) bus_put_data(mt_peek(&state.mt, addr));
        else (void)bus_get_data();
    }
}

/* Reset du 65C02 : RESB bas pendant quelques cycles, puis relâché ; il lit ensuite le vecteur $FFFC. */
static void cpu_reset(void)
{
    bus_hold_reset();
    held_cycles(RESET_CYCLES);
    bus_release_reset();
}

/* Écran du menu, dessiné dans la RAM vidéo du Microtan (32 x 16). */
static void menu_text(int row, const char *text)
{
    for (int c = 0; c < MT_COLS; c++) {
        char ch = *text ? *text++ : ' ';
        state.mt.mem[MT_VRAM_BASE + row * MT_COLS + c] = (uint8_t)ch;
        state.mt.chunky_cell[row * MT_COLS + c] = 0;
    }
}

static void menu_draw(void)
{
    char line[40];
    menu_text(0, MT_GAME_COUNT ? "JEUX MICROTAN     ECHAP:TANBUG" : "AUCUN JEU INTEGRE ECHAP:TANBUG");
    for (int i = 0; i < MT_ROWS - 2; i++) {
        if (i < MT_GAME_COUNT) snprintf(line, sizeof line, " %c  %s", 'A' + i, mt_games[i].name);
        else line[0] = 0;
        menu_text(1 + i, line);
    }
    menu_text(MT_ROWS - 1, "F1:RETOUR  F12:RESET");
}

/* Écran vidé (espaces, mode texte) : un jeu quitté laisse sinon ses graphismes, affichés en caractères
 * une fois le chunky coupé, et TANBUG n'efface que le bas de l'écran. */
static void screen_clear(void)
{
    for (int i = 0; i < MT_VRAM_SIZE; i++) {
        state.mt.mem[MT_VRAM_BASE + i] = ' ';
        state.mt.chunky_cell[i] = 0;
    }
}

static void requests_service(void)
{
    if (req_reset) {                            /* F12 : reset du Microtan, RAM conservée */
        req_reset = false; req_leave = false; req_game = -1; menu_open = false;
        mt_reset(&state.mt);
        screen_clear();
        cpu_reset();
    }
    if (req_menu && !menu_open) {               /* F1 : le 6502 est tenu en reset, le menu s'affiche */
        req_menu = false;
        menu_open = true;
        show_vdu = false;                       /* le menu s'affiche sur l'écran de base */
        bus_hold_reset();
        menu_draw();
    }
    if (menu_open && req_game >= 0) {           /* jeu : RAM chargée, amorce armée, reset relâché */
        int i = req_game;
        mt_cpu_regs r;
        req_game = -1; menu_open = false; req_leave = false;
        mt_reset(&state.mt);
        if (mt_snapshot_load(&state.mt, mt_games[i].data, mt_games[i].size, &r) == 0)
            mt_snapshot_arm_boot(&state.mt, &r, boot_stub);
        printf("jeu %s\n", mt_games[i].name);
        bus_release_reset();
    }
    if (menu_open && req_leave) {               /* Échap : retour à TANBUG, RAM conservée */
        req_leave = false; menu_open = false;
        mt_reset(&state.mt);
        screen_clear();
        bus_release_reset();
    }
}

int main(void)
{
    vreg_set_voltage(VREG_VSEL);
    sleep_ms(10);
    set_sys_clock_khz(DVI_TIMING.bit_clk_khz, true);
    stdio_init_all();
    tusb_init();

    (void)diag_layout[0];                       /* conservé par l'éditeur de liens pour les outils hôte */
    (void)diag_line_max; (void)diag_frames; (void)diag_late;
    mt_init(&state.mt, mt_rom, mt_charset, MT_RAM_SIZE);
#ifdef MT_TANEX
    mt_enable_tanex(&state.mt, mt_tanex_rom);
#endif
#ifdef MT_COLOUR_VDU
    mt_enable_colour_vdu(&state.mt);
    show_vdu = true;
#endif
#ifdef MT_SOUND
    /* PWM GPIO20 + DMA. Sur le cœur 0, pas sur le cœur 1 comme reload : l'IRQ DMA 1 d'audio.c (socle)
     * appelle memset, en flash, et le cœur 1 (vidéo) ne doit rien exécuter en flash (traits rouges). */
    audio_init(_AUDIO_PIN, AUDIO_RATE);
    /* Échantillons à la fréquence que la PWM consomme vraiment (règle 8 : horloge fractionnaire). */
    mt_enable_sound(&state.mt, audio_pwm_rate_q8(AUDIO_RATE), sound_sample, NULL);
#endif
    video_tables();

    dvi0.timing = &DVI_TIMING;
    dvi0.ser_cfg = DVI_DEFAULT_SERIAL_CONFIG;
    dvi_init(&dvi0, spin_lock_claim_unused(true), spin_lock_claim_unused(true));
    hw_set_bits(&bus_ctrl_hw->priority, BUSCTRL_BUS_PRIORITY_PROC1_BITS);
    multicore_launch_core1(core1_main);

    printf("Microtan 65 sur Neo6502 : RAM %u octets, %u Hz%s%s\n", (unsigned)state.mt.ram_size, (unsigned)MT_CLOCK_HZ,
           state.mt.tanex ? ", TANEX" : "", state.mt.sound ? ", son" : "");
    bus_init();
    cpu_reset();

    uint32_t deadline = time_us_32();
    for (;;) {
        if (menu_open) held_cycles(BATCH_CYCLES);   /* horloge maintenue, 6502 en reset */
        else run_cycles(BATCH_CYCLES);
        tuh_task();
        requests_service();
        key_service();
        /* Échéances absolues : un lot en retard est rattrapé ; au-delà de 5 lots, on repart de maintenant. */
        deadline += BATCH_US;
        int32_t ahead = (int32_t)(deadline - time_us_32());
        if (ahead > 0) sleep_us((uint64_t)ahead);
        else if (ahead < -5 * (int32_t)BATCH_US) deadline = time_us_32();
    }
}
