/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Rendu Télétexte du SAA5050 de la Colour VDU, d'après MAME (saa5050.cpp) : 12 x 20 pixels par caractère,
 * 8 couleurs (bit 0 rouge, bit 1 vert, bit 2 bleu). Codes de contrôle, mosaïques contiguës et séparées,
 * maintien graphique, double hauteur, clignotement, arrondi des caractères ; bit 7 du code : couleurs
 * inversées (câblage Mousepacket, MAME mpvdu.cpp).
 * Police : Bedstead (Ben Harris, Simon Tatham, CC0), bbc_teletext_font.h du socle, copiée en RAM.
 * Ajouts au rendu de MAME (qui lit 25 x 64 octets depuis 0) : adresse de début et curseur du MC6845.
 */
#ifndef TELETEXT_H
#define TELETEXT_H

#include <stdbool.h>
#include <stdint.h>

#include "mpvdu.h"

#define TT_COLS   64
#define TT_ROWS   25
#define TT_CHAR_W 12
#define TT_CHAR_H 20
#define TT_W      (TT_COLS * TT_CHAR_W)       /* 768 */
#define TT_H      (TT_ROWS * TT_CHAR_H)       /* 500 */

void tt_init(void);                           /* police en RAM (à appeler une fois) */

/* Rangées qui sont la moitié basse d'une double hauteur (à calculer une fois par image). */
void tt_frame_rows(const mpvdu *v, bool bottom[TT_ROWS]);

/* Ligne y (0-499) : TT_W octets de couleur 0-7. frame : compteur d'images (clignotements). */
void tt_render_line(const mpvdu *v, const bool bottom[TT_ROWS], int y, unsigned frame, uint8_t *out);

/* Même ligne, directement en trois plans 1 bpp (bit 0 du mot = pixel de gauche) centrés dans width pixels
 * (multiple de 32) : chemin du firmware, par motifs de 12 bits (identique à tt_render_line + sc_planes). */
void tt_render_planes(const mpvdu *v, const bool bottom[TT_ROWS], int y, unsigned frame, int width,
                      uint32_t *red, uint32_t *green, uint32_t *blue);

#endif
