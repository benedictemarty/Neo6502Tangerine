/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Menu à l'écran (OSD du socle, src/osd/osd.h) du Microtan 65 : disquettes TANDOS (unités 0: à 7:, images de
 * la clé USB ou du serveur TNFS « net: »), jeux intégrés, réinitialisation. Indépendant de la plate-forme :
 * la plate-forme passe les touches (mm_key), exécute les actions rendues et dessine la surface (mm_draw).
 * Grille de MM_COLS x MM_ROWS cellules de 8 x 8 (120 x 34 en 960 x 544).
 */
#ifndef MT_MENU_H
#define MT_MENU_H

#include <stdbool.h>
#include <stdint.h>

#include "disks.h"

#ifndef OSD_COLS
#define OSD_COLS 120
#endif
#ifndef OSD_ROWS
#define OSD_ROWS 34
#endif
#include "osd/osd.h"
#include "osd/osd_netcfg.h"

/* Touches : ASCII, plus ces codes (code d'usage HID | 0x100, comme le menu de l'Oric). */
#define MM_KEY_UP     0x152
#define MM_KEY_DOWN   0x151
#define MM_KEY_LEFT   0x150
#define MM_KEY_RIGHT  0x14F
#define MM_KEY_PGUP   0x14B
#define MM_KEY_PGDN   0x14E
#define MM_KEY_HOME   0x14A
#define MM_KEY_END    0x14D
#define MM_KEY_ENTER  0x0D
#define MM_KEY_ESC    0x1B
#define MM_KEY_DEL    0x7F
#define MM_KEY_BS     0x08

#define MM_FILES      64
#define MM_VISIBLE    18
#define MM_GAMES      16
#define MM_TARGET_TAPE (-1)
#define MM_TARGET_GAMES (-2)       /* sélecteur des jeux .m65/.dmp de la clé et du réseau */
enum { MM_SCAN_DISK, MM_SCAN_WAV, MM_SCAN_GAME };

enum { MM_PAGE_MAIN, MM_PAGE_BROWSE, MM_PAGE_GAMES, MM_PAGE_NET };

enum {
    MM_ACT_NONE,
    MM_ACT_INSERT,      /* unit, file (index dans files) */
    MM_ACT_EJECT,       /* unit */
    MM_ACT_RO,          /* unit : bascule lecture seule (réinsertion) */
    MM_ACT_GEOMETRY,    /* unit : géométrie auto -> 9 -> 10 (réinsertion) */
    MM_ACT_GAME,        /* game */
    MM_ACT_RESET,
    MM_ACT_RESUME,
    MM_ACT_RESCAN,      /* relire les fichiers (clé, réseau) */
    MM_ACT_TAPE_INSERT, /* file : bande à lire (démarre aussitôt) */
    MM_ACT_TAPE_EJECT,
    MM_ACT_TAPE_RECORD, /* bascule l'enregistrement (nouveau fichier sur la clé) */
    MM_ACT_KEYBOARD,    /* bascule QWERTY / AZERTY */
    MM_ACT_GAME_FILE,   /* file : jeu .m65/.dmp à charger */
    MM_ACT_NET_SAVE,    /* page Réseau validée : la plate-forme écrit les réglages (menu.nc) et relance le montage */
    MM_ACT_TAPE_SPEED,  /* bascule la vitesse de lecture de la cassette (normale / demi) */
};

typedef struct {
    int type, unit, file, game;
} mm_action;

typedef struct {
    char     name[DK_PATH_MAX];     /* chemin complet (« net:/… » pour le réseau) */
    uint32_t size;
} mm_file;

typedef struct {
    /* Fourni par la plate-forme */
    dk_set     *disks;              /* NULL : pas de TANDOS (moniteur sans pilote de disque) */
    const char *games[MM_GAMES];
    int         ngames;
    bool        usb, net;           /* clé montée ; volume réseau monté */
    const char *net_label;          /* serveur (affiché) */
    const char *cfg;                /* texte de MICROTAN.CFG (lu à l'ouverture de la page Réseau ; NULL : vide) */
    osd_netcfg_t nc;                /* page Réseau (osd_netcfg.h du socle) ; recherche des réseaux : osd_netcfg_scan_pending */
    const char *title;
    bool        keyboard;           /* entrée « clavier » présente (clavier USB) */
    bool        azerty;
    /* Cassette (TANEX) : fournie par la plate-forme */
    bool        tape;               /* entrées cassette présentes */
    const char *tape_name;          /* bande en lecture ("" : aucune) */
    bool        tape_playing;
    uint32_t    tape_seconds;       /* position */
    bool        tape_half;          /* lecture à demi-vitesse */
    const char *rec_name;           /* enregistrement en cours ("" : aucun) */
    /* Fichiers proposés (mm_scan) */
    mm_file     files[MM_FILES];
    int         nfiles;
    /* Navigation */
    int         page, cursor, scroll, target;   /* target : unité du sélecteur, MM_TARGET_TAPE : cassette */
    char        message[96];
    bool        error;
} mt_menu;

void mm_init(mt_menu *m);
/* Ouverture : retour à la page principale (le curseur est gardé). */
void mm_open(mt_menu *m);
/* Liste les .img (et .dsk) — ou les .wav, .tap et .hex, ou les .m65/.dmp — de la clé et du réseau (racine), triés, réseau à la suite. */
int  mm_scan(mt_menu *m);
int  mm_scan_kind(mt_menu *m, int kind);     /* MM_SCAN_DISK, MM_SCAN_WAV, MM_SCAN_GAME */
mm_action mm_key(mt_menu *m, int key);
void mm_message(mt_menu *m, bool error, const char *text);
void mm_draw(const mt_menu *m, osd_surface_t *s);
/* Texte de la surface, une ligne par rangée (tests) ; out : OSD_ROWS * (OSD_COLS + 1) + 1 octets. */
void mm_surface_text(const osd_surface_t *s, char *out);

#endif
