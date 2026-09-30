/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Mise à l'échelle d'une ligne Microtan (32 octets, bit 7 = pixel de gauche) pour la sortie DVI
 * 1 bpp de PicoDVI (mots de 32 bits, bit 0 = pixel de gauche). Portable, testé sur PC.
 */
#ifndef SCALE_H
#define SCALE_H

#include <stdint.h>

#define SC_SCALE_X 3

/* Table : octet -> 8 x SC_SCALE_X pixels (bit 0 = pixel de gauche). */
void sc_init(uint32_t table[256]);

/* Écrit width pixels (multiple de 32) dans words, l'image de 256 x SC_SCALE_X pixels centrée. */
void sc_line(const uint32_t table[256], const uint8_t bytes[32], uint32_t *words, int width);

/* Ligne Microtan (0-255) affichée sur la ligne d d'un écran de height lignes (plus proche voisin). */
int sc_source_line(int d, int height);

#endif
