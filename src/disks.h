/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Disquettes TANDOS par neo_storage (socle) : une image .img par unité logique 0-7, ouverte sur la clé USB
 * (chemin sans préfixe) ou sur le serveur TNFS (« net:/NOM »), lue et écrite en flux. Partagé par mt_host
 * et le firmware ; configuration persistante MICROTAN.CFG (clé USB).
 */
#ifndef DISKS_H
#define DISKS_H

#include <stdbool.h>
#include <stdint.h>

#include "tandos.h"
#include "devices/neo_storage.h"

#define DK_PATH_MAX   64
#define DK_CONFIG     "MICROTAN.CFG"

typedef struct {
    char       path[DK_PATH_MAX];   /* "" : vide */
    bool       ro;                  /* lecture seule demandée */
    bool       forced_ro;           /* ouverte en lecture seule faute de droit d'écriture */
    int        spt;                 /* 0 : géométrie d'après la taille ; 9 ou 10 */
    bool       pending;             /* configurée mais pas encore ouverte (réseau absent…) : path gardé */
    neo_file_t file;
} dk_unit;

typedef struct {
    tandos    *card;
    dk_unit    unit[TD_UNITS];
    char       net[DK_PATH_MAX];    /* serveur TNFS « HÔTE[:PORT] » ("" : aucun) */
    char       wifi[33], wifi_pass[65];
    bool       azerty;              /* clavier=azerty (défaut : qwerty) */
    bool       tape_half;           /* bande=demi : cassette lue à demi-vitesse (défaut : normale) */
} dk_set;

void dk_init(dk_set *d, tandos *card);
/* Insère `path` dans `unit` ; false (unité vidée) si le fichier est absent ou de géométrie inconnue. */
bool dk_insert(dk_set *d, int unit, const char *path, bool ro, int spt);
void dk_eject(dk_set *d, int unit);
void dk_eject_all(dk_set *d);
bool dk_failed(const dk_set *d, int unit);          /* erreur d'accès depuis l'insertion */
const char *dk_name(const dk_set *d, int unit);     /* nom affichable (sans répertoire) ou "" */

/* MICROTAN.CFG : « clé=valeur » par ligne, # commentaire. Clés : uniteN=CHEMIN, lectureN=1, secteursN=9|10,
 * reseau=HÔTE[:PORT], wifi=SSID, wifi_mdp=MOT, clavier=azerty|qwerty, bande=normale|demi. */
bool dk_config_value(const char *text, const char *key, char *out, int n);
void dk_config_parse(dk_set *d, const char *text);
/* Texte de configuration : lignes inconnues et commentaires de `old` gardés, clés de dk_set réécrites. */
int  dk_config_format(const dk_set *d, const char *old, char *out, int n);
/* Applique la configuration aux unités ; une image introuvable reste en attente (pending). */
void dk_config_apply(dk_set *d);
/* Réessaie les unités en attente (après le montage de la clé ou du réseau) ; nombre d'insertions réussies. */
int  dk_retry_pending(dk_set *d);
/* Volume perdu (clé retirée, modem débranché) : ses unités sont vidées et mises en attente (chemin gardé). */
int  dk_suspend_volume(dk_set *d, int vol);

#endif
