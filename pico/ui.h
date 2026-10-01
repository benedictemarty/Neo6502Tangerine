/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Menu à l'écran (F1) du firmware : OSD du socle dessiné par le cœur 0 dans une surface cachée, affiché par
 * le cœur 1 à la place de l'image ; clé USB (FatFs), réseau net: (modem Wi-Fi), MICROTAN.CFG, disquettes.
 * Le Microtan continue de tourner derrière le menu (l'horloge du 65C02 n'est pas arrêtée) ; le clavier va au menu.
 */
#ifndef UI_H
#define UI_H

#include <stdbool.h>
#include <stdint.h>

#include "microtan.h"

#define OSD_COLS 120
#define OSD_ROWS 34
#define OSD_NO_DITHER 1
#define OSD_HOT          __attribute__((section(".time_critical.osd")))
#define OSD_FONT_SECTION __attribute__((section(".time_critical.osd_font")))
#include "mt_menu.h"

extern volatile bool osd_visible;
extern osd_surface_t osd_surfaces[2];
extern volatile int osd_front;

/* tandos : NULL sans carte TANDOS ; games : noms des jeux intégrés. */
void ui_init(mt_machine *mt, tandos *card, const char *const *games, int ngames);
/* Boucle principale, entre deux lots de cycles : clé USB, réseau, touches du menu, dessin. */
void ui_poll(void);
/* Rappels du clavier : true si la touche est prise par le menu. */
bool ui_hid_key(uint8_t keycode);
bool ui_ascii_key(int code);
void ui_toggle(void);

/* Fournis par main.c */
void ui_start_game(int game);
/* Instantané lu en flux (fichier de la clé ou du réseau) puis démarré par l'amorce ; false si illisible. */
bool ui_start_snapshot(bool (*read)(void *, uint32_t, uint8_t *, uint32_t), void *ctx, uint32_t size, const char *name);
void ui_reset(void);

#endif
