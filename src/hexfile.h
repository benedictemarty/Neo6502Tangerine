/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Listings .HEX annotés du Microtan 65 (collection TOSEC) : texte libre, et blocs entre une ligne « { » et une
 * ligne « } » faits de lignes « AAAA OO OO ... » (adresse, octets séparés par un espace), suivies ou non d'une
 * tabulation et d'un commentaire. Les blocs sont appliqués dans l'ordre : les derniers corrigent les premiers.
 * Hors des blocs tout est ignoré, y compris les correctifs désactivés (« //{ »). Dans un bloc, les lignes
 * vides et « // » sont ignorées ; toute autre ligne refuse le fichier. Chargement en RAM, sans lancement
 * (l'adresse de départ n'est donnée que dans le texte : commande G de TANBUG).
 */
#ifndef HEXFILE_H
#define HEXFILE_H

#include <stdbool.h>
#include <stdint.h>

#include "microtan.h"

#define HEX_LINE_MAX 160            /* au-delà, seule la fin d'un commentaire peut être coupée */

typedef enum {
    HEX_OK,
    HEX_ERR_READ,                   /* lecture impossible */
    HEX_ERR_SYNTAX,                 /* ligne de bloc ou accolade incorrecte */
    HEX_ERR_UNCLOSED,               /* « { » sans « } » */
    HEX_ERR_EMPTY,                  /* aucun octet */
    HEX_ERR_RAM,                    /* adresse hors de la RAM présente */
} hex_status;

typedef struct {
    uint32_t bytes;                 /* octets écrits, correctifs compris */
    uint16_t first, last;           /* adresses extrêmes */
    uint32_t line;                  /* ligne fautive (erreurs), à partir de 1 */
} hex_info;

typedef bool (*hex_read_fn)(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len);

/* Vérifie tout le fichier, puis l'écrit par le bus (mt_write). En cas d'erreur, rien n'est écrit (sauf si une
 * lecture échoue pendant la seconde passe). */
hex_status hex_load_stream(mt_machine *m, hex_read_fn read, void *ctx, uint32_t size, hex_info *info);
const char *hex_status_text(hex_status s);

#endif
