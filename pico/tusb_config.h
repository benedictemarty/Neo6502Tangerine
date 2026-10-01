/* SPDX-License-Identifier: EUPL-1.2 */
/* TinyUSB : hôte sur le port natif, clavier HID, clé USB (MSC) et modem Wi-Fi (CDC), derrière un hub éventuel. */
#ifndef TUSB_CONFIG_H
#define TUSB_CONFIG_H

#define CFG_TUSB_RHPORT0_MODE       OPT_MODE_HOST
#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN          __attribute__((aligned(4)))

#define CFG_TUH_ENABLED             1
#define CFG_TUH_ENUMERATION_BUFSIZE 512     /* descripteurs des claviers multimédia (règle commune Neo6502) */
#define CFG_TUH_HUB                 1
#define CFG_TUH_DEVICE_MAX          4
#define CFG_TUH_HID                 4
#define CFG_TUH_HID_EPIN_BUFSIZE    64
#define CFG_TUH_HID_EPOUT_BUFSIZE   64
#define CFG_TUH_MSC                 1       /* clé USB : msc_app.c du socle (FatFs) */

/* Modem Wi-Fi Neo6502picowifi (réseau net:, neo_cdc_serial.c du socle) : port AT + port TNFS */
#ifndef CFG_TUH_CDC
#define CFG_TUH_CDC                 0
#endif
#if CFG_TUH_CDC
#ifndef CFG_TUH_CDC_RX_BUFSIZE
#define CFG_TUH_CDC_RX_BUFSIZE      128
#endif
#ifndef CFG_TUH_CDC_TX_BUFSIZE
#define CFG_TUH_CDC_TX_BUFSIZE      128
#endif
/* Ligne à l'énumération : DTR + RTS, 9600 8N1 (comme le socle) */
#define CFG_TUH_CDC_LINE_CONTROL_ON_ENUM 0x03
#define CFG_TUH_CDC_LINE_CODING_ON_ENUM  { 9600, CDC_LINE_CODING_STOP_BITS_1, CDC_LINE_CODING_PARITY_NONE, 8 }
#endif

#endif
