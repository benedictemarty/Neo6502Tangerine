/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Fichiers .TAP de l'émulateur Windows de Geoff MacDonald (ReadMe v1.1) : « direct dumps of Microtan tapes »,
 * chargés en RAM sans lancement automatique. Format : nom (8 octets), adresse de fin puis de début (2 octets
 * chacune, poids fort d'abord), données (de début à fin incluses, comme la commande D d'XBUG). C'est le
 * contenu logique d'un fichier de cassette d'XBUG, sans la somme de contrôle : cassette « rapide ».
 */
#ifndef TAPFILE_H
#define TAPFILE_H

#include <stdbool.h>
#include <stdint.h>

#include "microtan.h"

#define TAP_HEADER 12

typedef struct {
    char     name[9];               /* nom XBUG (8 caractères, espaces compris) */
    uint16_t start, end;            /* bornes incluses */
} tap_info;

typedef bool (*tap_read_fn)(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len);

/* En-tête : false si ce n'est pas un .TAP (fin < début, ou taille incohérente). */
bool tap_parse(const uint8_t header[TAP_HEADER], uint32_t size, tap_info *info);
/* Charge les données par le bus (mt_write) ; false si illisible. */
bool tap_load_stream(mt_machine *m, tap_read_fn read, void *ctx, uint32_t size, tap_info *info);

#endif
