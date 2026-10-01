/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Conversion d'un rapport clavier USB HID (mode boot) en codes ASCII du Microtan.
 * Portable : utilisé par le firmware (TinyUSB) et testé sur PC.
 */
#ifndef HID_KEYS_H
#define HID_KEYS_H

#include <stdint.h>

#define HK_MOD_LCTRL  0x01
#define HK_MOD_LSHIFT 0x02
#define HK_MOD_RCTRL  0x10
#define HK_MOD_RSHIFT 0x20
#define HK_MOD_RALT   0x40          /* AltGr */

/* Disposition du clavier USB (codes HID positionnels). */
enum { HK_QWERTY, HK_AZERTY };
void hk_set_layout(int layout);
int  hk_layout(void);

/*
 * Code ASCII (7 bits) d'une touche HID enfoncée, ou -1 si la touche n'en produit pas.
 * Disposition QWERTY US (défaut) ou AZERTY français (hk_set_layout). Lettres en majuscules sans Maj
 * (TANBUG et le BASIC attendent des majuscules), en minuscules avec Maj ; Ctrl+lettre donne le code de
 * contrôle. AZERTY : rangée des chiffres comme sur le clavier (& é " ' ( - è _ ç à sans Maj, chiffres avec
 * Maj) ; é è ç à, absents de l'ASCII 7 bits du Microtan, donnent leur chiffre (2 7 9 0) ; AltGr :
 * ~ # { [ | ` \ ^ @ ] }.
 */
int hk_to_ascii(uint8_t keycode, uint8_t modifiers);

/*
 * Touches nouvellement enfoncées entre deux rapports (6 codes chacun) : écrit leurs codes
 * ASCII dans out (au plus 6) et renvoie leur nombre.
 */
int hk_new_keys(const uint8_t prev[6], const uint8_t cur[6], uint8_t modifiers, uint8_t out[6]);

/* Codes HID nouvellement enfoncés (touches de fonction comprises) ; renvoie leur nombre. */
int hk_new_raw(const uint8_t prev[6], const uint8_t cur[6], uint8_t out[6]);

#define HK_F1  0x3A
#define HK_F2  0x3B
#define HK_F12 0x45
#define HK_ESC 0x29

#endif
