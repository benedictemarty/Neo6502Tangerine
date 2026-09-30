/* SPDX-License-Identifier: EUPL-1.2 */
/* TinyUSB : hôte sur le port natif, clavier HID (derrière un hub éventuel). */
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

#endif
