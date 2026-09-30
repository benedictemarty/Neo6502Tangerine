/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Carte Olimex Neo6502 (RP2040 + W65C02S).
 * GPIO0-7 : bus 6502 (via 74LVC245), 8-10 : OE1#/OE2#/OE3#, 11 : RW, 12-19 : DVI, 20 : audio,
 * 21 : PHI2, 25 : IRQB, 26 : RESB, 27 : NMIB, 28/29 : UART0 (netlist Olimex rev B1).
 * Pas de LED par défaut : GPIO25 pilote l'IRQ du 65C02.
 */
#ifndef _BOARDS_OLIMEX_NEO6502_H
#define _BOARDS_OLIMEX_NEO6502_H

#define OLIMEX_NEO6502

#define PICO_DEFAULT_UART           0
#define PICO_DEFAULT_UART_TX_PIN    28
#define PICO_DEFAULT_UART_RX_PIN    29

/* Flash ZD25Q16 (2 Mo), lecture 03h ; diviseur 8 : l'horloge système monte à 295,2 MHz (DVI). */
#define PICO_BOOT_STAGE2_CHOOSE_GENERIC_03H 1
#define PICO_FLASH_SPI_CLKDIV       8
#define PICO_FLASH_SIZE_BYTES       (2 * 1024 * 1024)

#define PICO_RP2040_B0_SUPPORTED    1

#endif
