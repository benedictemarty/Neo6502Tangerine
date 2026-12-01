/* SPDX-License-Identifier: EUPL-1.2 */
/* Tests du menu OSD (src/mt_menu.c) et des disquettes par neo_storage (src/disks.c), volumes en mémoire. */
#define NEO_STORAGE_IMPL
#include "devices/neo_storage.h"
#include "../src/mt_menu.h"
#include "../src/wavfile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int failures, passes;

#define CHECK(cond) do { \
    if (cond) passes++; \
    else { failures++; printf("FAIL  %s:%d  %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

static uint8_t img_a[80 * 10 * 256], img_b[40 * 10 * 256], img_c[80 * 9 * 256], cfg[512];
static neo_mem_file_t usb_files[] = {
    { "zorro.img", img_b, sizeof img_b, sizeof img_b },
    { "MAITRE.IMG", img_a, sizeof img_a, sizeof img_a },
    { "notes.txt", cfg, 5, 0 },
    { "neuve.img", img_c, sizeof img_c, sizeof img_c },
    { "MICROTAN.CFG", cfg, 0, sizeof cfg },
};
static neo_mem_volume_t usb = { usb_files, 5 };
static uint8_t net_img[35 * 10 * 256];
static neo_mem_file_t net_files[] = { { "JEUX.IMG", net_img, sizeof net_img, 0 } };   /* lecture seule */
static neo_mem_volume_t net = { net_files, 1 };

static tandos td;
static dk_set dk;
static mt_menu mm;
static osd_surface_t surf;
static char text[OSD_ROWS * (OSD_COLS + 1) + 1];

static const char *draw(void)
{
    mm_draw(&mm, &surf);
    mm_surface_text(&surf, text);
    return text;
}

static void setup(bool with_net)
{
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &usb);
    neo_storage_set(NEO_VOL_NET, "Réseau", with_net ? &neo_storage_mem_ops : NULL, &net);
    td_init(&td, NULL);
    dk_init(&dk, &td);
    mm_init(&mm);
    mm.disks = &dk;
    mm.games[0] = "INVADERS";
    mm.games[1] = "ASTEROIDS";
    mm.ngames = 2;
    mm.net_label = "192.168.1.10";
    mm_open(&mm);
}

static void test_disks(void)
{
    setup(true);
    CHECK(dk_insert(&dk, 0, "MAITRE.IMG", false, 0));
    CHECK(td.drv[0].side[0].present && td.drv[0].side[0].tracks == 80 && td.drv[0].side[0].write);
    CHECK(!strcmp(dk_name(&dk, 0), "MAITRE.IMG"));
    CHECK(dk_insert(&dk, 3, "net:/JEUX.IMG", false, 0));         /* fichier non inscriptible : lecture seule */
    CHECK(dk.unit[3].forced_ro && !td.drv[1].side[1].write && td.drv[1].side[1].tracks == 35);
    CHECK(!strcmp(dk_name(&dk, 3), "JEUX.IMG"));
    CHECK(dk_insert(&dk, 1, "neuve.img", true, 9));
    CHECK(td.drv[0].side[1].spt == 9 && td.drv[0].side[1].tracks == 80 && !td.drv[0].side[1].write);
    CHECK(!dk_insert(&dk, 2, "notes.txt", false, 0));             /* géométrie inconnue */
    CHECK(!dk.unit[2].path[0] && !td.drv[1].side[0].present);
    CHECK(!dk_insert(&dk, 2, "absent.img", false, 0));
    dk_eject(&dk, 0);
    CHECK(!dk.unit[0].path[0] && !td.drv[0].side[0].present && td.drv[0].side[1].present);
    dk_eject_all(&dk);
    CHECK(!td.drv[0].side[1].present && !td.drv[1].side[1].present);
}

static void test_config(void)
{
    setup(false);
    char v[64];
    const char *t = "# commentaire\n  unite0=MAITRE.IMG\nlecture0=1\nreseau=10.0.0.2:16384 \nunite3=net:/JEUX.IMG\n"
                    "secteurs1=9\nunite1=neuve.img\nautre=garde\n";
    CHECK(dk_config_value(t, "reseau", v, sizeof v) && !strcmp(v, "10.0.0.2:16384"));
    CHECK(!dk_config_value(t, "wifi", v, sizeof v));
    dk_config_parse(&dk, t);
    CHECK(!strcmp(dk.unit[0].path, "MAITRE.IMG") && dk.unit[0].ro && !strcmp(dk.net, "10.0.0.2:16384"));
    CHECK(dk.unit[1].spt == 9 && !dk.unit[2].path[0]);
    dk_config_apply(&dk);                                        /* pas de réseau : unité 3 en attente */
    CHECK(td.drv[0].side[0].present && !td.drv[0].side[0].write && td.drv[0].side[1].spt == 9);
    CHECK(dk.unit[3].pending && !td.drv[1].side[1].present && !strcmp(dk.unit[3].path, "net:/JEUX.IMG"));
    neo_storage_set(NEO_VOL_NET, "Réseau", &neo_storage_mem_ops, &net);
    CHECK(dk_retry_pending(&dk) == 1 && !dk.unit[3].pending && td.drv[1].side[1].present);
    /* Clé retirée : unités 0 et 1 en attente, l'unité réseau reste ; clé rebranchée : réinsérées. */
    CHECK(dk_suspend_volume(&dk, NEO_VOL_USB) == 2);
    CHECK(dk.unit[0].pending && dk.unit[1].pending && !dk.unit[3].pending && !td.drv[0].side[0].present);
    CHECK(td.drv[1].side[1].present && !strcmp(dk.unit[0].path, "MAITRE.IMG"));
    CHECK(dk_retry_pending(&dk) == 2 && td.drv[0].side[0].present && td.drv[0].side[1].spt == 9);
    char out[512];
    dk_eject(&dk, 1);
    int n = dk_config_format(&dk, t, out, sizeof out);
    CHECK(n > 0 && strstr(out, "# commentaire\n") && strstr(out, "autre=garde\n") && strstr(out, "reseau=10.0.0.2:16384"));
    CHECK(strstr(out, "unite0=MAITRE.IMG\nlecture0=1\n") && strstr(out, "unite3=net:/JEUX.IMG\n"));
    CHECK(!strstr(out, "unite1=") && !strstr(out, "secteurs1=") && strstr(out, "clavier=qwerty\n"));
    CHECK(!dk.azerty);
    CHECK(!dk.tape_half && strstr(out, "bande=normale\n"));
    dk_config_parse(&dk, "bande=demi\n");
    CHECK(dk.tape_half);
    CHECK(dk_config_format(&dk, "bande=normale\nautre=1\n", out, sizeof out) > 0);
    CHECK(strstr(out, "bande=demi\n") && !strstr(out, "bande=normale") && strstr(out, "autre=1\n"));
    dk_config_parse(&dk, "clavier=qwerty\n");                    /* clé absente : vitesse normale */
    CHECK(!dk.tape_half);
    dk_config_parse(&dk, "clavier=azerty\n");
    CHECK(dk.azerty);
    n = dk_config_format(&dk, "clavier=qwerty\nautre=1\n", out, sizeof out);
    CHECK(n > 0 && strstr(out, "clavier=azerty\n") && !strstr(out, "clavier=qwerty") && strstr(out, "autre=1\n"));
    dk_config_parse(&dk, t);
    CHECK(dk_config_format(&dk, t, out, 20) < 0);                /* tampon trop petit */
    n = dk_config_format(&dk, "", out, sizeof out);
    CHECK(n > 0 && out[0] == '#' && strstr(out, "unite0=MAITRE.IMG"));
    CHECK(neo_file_save(NEO_VOL_USB, DK_CONFIG, (const uint8_t *)out, (uint32_t)n));
    dk_set again;
    dk_init(&again, NULL);
    uint32_t got;
    char back[512] = { 0 };
    CHECK(neo_file_load(NEO_VOL_USB, DK_CONFIG, (uint8_t *)back, sizeof back - 1, &got, false) && got == (uint32_t)n);
    dk_config_parse(&again, back);
    CHECK(!strcmp(again.unit[0].path, "MAITRE.IMG") && again.unit[0].ro && !strcmp(again.unit[3].path, "net:/JEUX.IMG"));
}

static bool fail_read(void *h, uint32_t offset, uint8_t *buf, uint32_t len)
{
    (void)h; (void)offset; (void)buf; (void)len;
    return false;
}

static void *fail_open(void *vol, const char *path, int mode, uint32_t *size)
{
    (void)vol; (void)path; (void)mode; (void)size;
    return NULL;
}

/* MICROTAN.CFG qui ne peut pas être lu en entier : signalé, et jamais réécrit. */
static void test_config_limits(void)
{
    static uint8_t data[3000], before[3000];
    static neo_mem_file_t file[] = { { "MICROTAN.CFG", data, 0, sizeof data } };
    static neo_mem_volume_t vol = { file, 1 };
    static neo_mem_volume_t empty = { file, 0 };
    char text[DK_CONFIG_MAX];

    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &empty);
    CHECK(dk_config_load(text) == DK_CFG_ABSENT && !text[0] && !dk_config_problem(DK_CFG_ABSENT));
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &vol);

    /* 1 023 octets : le plus long fichier accepté */
    memset(data, '#', sizeof data);
    memcpy(data, "bande=demi\n", 11);
    file[0].size = DK_CONFIG_MAX - 1;
    CHECK(dk_config_load(text) == DK_CFG_OK && strlen(text) == DK_CONFIG_MAX - 1 && !dk_config_problem(DK_CFG_OK));
    CHECK(dk_config_write(DK_CFG_OK, "clavier=azerty\n", 15) && file[0].size == 15 && !memcmp(data, "clavier=azerty\n", 15));
    CHECK(dk_config_write(DK_CFG_ABSENT, "bande=demi\n", 11) && file[0].size == 11);

    /* 1 024 octets et plus : seules les lignes entières qui tiennent, fichier intact */
    memset(data, '#', sizeof data);
    memcpy(data, "bande=demi\nclavier=azerty\n", 26);
    memcpy(data + 1010, "\nunite0=LONGNOM.IMG\n", 21);        /* ligne à cheval sur la limite */
    file[0].size = DK_CONFIG_MAX;
    memcpy(before, data, sizeof data);
    dk_cfg_status st = dk_config_load(text);
    CHECK(st == DK_CFG_TOO_LONG && strlen(text) == 1011 && text[1010] == '\n' && !strstr(text, "unite0"));
    dk_config_parse(&dk, text);
    CHECK(dk.tape_half && dk.azerty && !dk.unit[0].path[0]);
    CHECK(dk_config_problem(st) && strstr(dk_config_problem(st), "1 023") && strlen(dk_config_problem(st)) < 94);
    CHECK(!dk_config_write(st, "bande=normale\n", 14));
    CHECK(file[0].size == DK_CONFIG_MAX && !memcmp(before, data, sizeof data));
    file[0].size = sizeof data;
    CHECK(dk_config_load(text) == DK_CFG_TOO_LONG);
    memset(data, 'x', sizeof data);                             /* aucune fin de ligne */
    CHECK(dk_config_load(text) == DK_CFG_TOO_LONG && !text[0]);

    /* Octet nul (fichier en UTF-16, secteur abîmé) : illisible */
    memcpy(data, "bande=demi\n\0clavier=azerty\n", 27);
    file[0].size = 27;
    st = dk_config_load(text);
    CHECK(st == DK_CFG_UNREADABLE && !text[0] && dk_config_problem(st));
    CHECK(!dk_config_write(st, "bande=normale\n", 14) && file[0].size == 27);

    /* Erreur de lecture, ou d'ouverture d'un fichier présent : illisible, jamais pris pour absent */
    static neo_storage_ops_t bad;
    bad = neo_storage_mem_ops;
    bad.read = fail_read;
    neo_storage_set(NEO_VOL_USB, "Clé USB", &bad, &vol);
    CHECK(dk_config_load(text) == DK_CFG_UNREADABLE && !text[0]);
    bad = neo_storage_mem_ops;
    bad.open = fail_open;
    CHECK(dk_config_load(text) == DK_CFG_UNREADABLE);
    file[0].name = "microtan.cfg";                              /* FAT : casse indifférente */
    CHECK(dk_config_load(text) == DK_CFG_UNREADABLE);
    neo_storage_set(NEO_VOL_USB, "Clé USB", &bad, &empty);
    CHECK(dk_config_load(text) == DK_CFG_ABSENT);
    file[0].name = "MICROTAN.CFG";

    /* Texte à écrire trop long pour être relu : refusé */
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &vol);
    static char big[DK_CONFIG_MAX + 1];
    memset(big, '#', DK_CONFIG_MAX);
    CHECK(!dk_config_write(DK_CFG_OK, big, DK_CONFIG_MAX) && file[0].size == 27);
    CHECK(!dk_config_write(DK_CFG_OK, big, -1));
}

static void test_menu_main(void)
{
    setup(true);
    dk_insert(&dk, 0, "MAITRE.IMG", true, 0);
    const char *t = draw();
    CHECK(strstr(t, "Disquettes TANDOS") != NULL);
    CHECK(strstr(t, "0:") && strstr(t, "MAITRE.IMG") && strstr(t, "prot") && strstr(t, "2 + face"));
    CHECK(strstr(t, "7:") && strstr(t, " vide "));
    CHECK(strstr(t, "Jeux int") && strstr(t, "(2)") && strstr(t, "Reprendre"));
    CHECK(strstr(t, "pas de cl") || strstr(t, "cle USB pr") || strstr(t, "USB"));
    CHECK(mm_key(&mm, MM_KEY_ESC).type == MM_ACT_RESUME);
    mm_action a = mm_key(&mm, MM_KEY_DEL);
    CHECK(a.type == MM_ACT_EJECT && a.unit == 0);
    mm_key(&mm, '5');
    CHECK(mm.cursor == 5);
    a = mm_key(&mm, 'l');
    CHECK(a.type == MM_ACT_RO && a.unit == 5);
    CHECK(mm_key(&mm, 'G').type == MM_ACT_GEOMETRY);
    mm_key(&mm, MM_KEY_UP);
    CHECK(mm.cursor == 4);
    mm_key(&mm, MM_KEY_HOME);
    mm_key(&mm, MM_KEY_UP);                                      /* bouclage : dernière entrée */
    CHECK(mm.cursor == 13);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_RESUME);
    mm_key(&mm, MM_KEY_UP);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_RESET);
    mm_key(&mm, MM_KEY_UP);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_RESCAN);
    mm_key(&mm, MM_KEY_UP);                                      /* page Réseau (test_menu_net) */
    mm_key(&mm, MM_KEY_UP);                                      /* jeux de la clé et du réseau */
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_NONE && mm.page == MM_PAGE_BROWSE && mm.target == MM_TARGET_GAMES);
    mm_key(&mm, MM_KEY_ESC);
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 9);
    mm_key(&mm, MM_KEY_UP);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_NONE && mm.page == MM_PAGE_GAMES);
    t = draw();
    CHECK(strstr(t, "INVADERS") && strstr(t, "ASTEROIDS"));
    mm_key(&mm, MM_KEY_DOWN);
    a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_GAME && a.game == 1);
    a = mm_key(&mm, 'a');
    CHECK(a.type == MM_ACT_GAME && a.game == 0);
    CHECK(mm_key(&mm, 'C').type == MM_ACT_NONE);                 /* pas de 3e jeu */
    mm_key(&mm, MM_KEY_ESC);
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 8);

    /* Sans TANDOS : pas d'unités */
    mm.disks = NULL;
    mm_open(&mm);
    t = draw();
    CHECK(!strstr(t, "Disquettes TANDOS") && strstr(t, "Jeux int"));
}

static void test_menu_browse(void)
{
    setup(true);
    dk_insert(&dk, 0, "MAITRE.IMG", false, 0);
    mm_action a = mm_key(&mm, MM_KEY_ENTER);                     /* unité 0 : sélecteur */
    CHECK(a.type == MM_ACT_NONE && mm.page == MM_PAGE_BROWSE && mm.target == 0);
    CHECK(mm.usb && mm.net && mm.nfiles == 4);                   /* 3 images de la clé (txt, CFG exclus) + réseau */
    CHECK(!strcmp(mm.files[0].name, "MAITRE.IMG") && !strcmp(mm.files[1].name, "neuve.img") &&
          !strcmp(mm.files[2].name, "zorro.img") && !strcmp(mm.files[3].name, "net:/JEUX.IMG"));
    CHECK(mm.cursor == 1);                                       /* sur l'image en place */
    const char *t = draw();
    CHECK(strstr(t, "(aucune : ") && strstr(t, "zorro.img") && strstr(t, "JEUX.IMG") && strstr(t, "200 Ko"));
    mm.page = MM_PAGE_MAIN;                                      /* état du réseau : page principale */
    t = draw();
    CHECK(strstr(t, "seau : net: sur 192.168.1.10"));
    mm.page = MM_PAGE_BROWSE;
    mm_key(&mm, 'z');
    CHECK(mm.cursor == 3);
    mm_key(&mm, 'J');
    CHECK(mm.cursor == 4);
    a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_INSERT && a.unit == 0 && !strcmp(mm.files[a.file].name, "net:/JEUX.IMG"));
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 0);
    mm_key(&mm, '2');
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.page == MM_PAGE_BROWSE && mm.target == 2 && mm.cursor == 0);
    a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_EJECT && a.unit == 2);
    mm_key(&mm, MM_KEY_ENTER);
    mm_key(&mm, MM_KEY_ESC);
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 2);

    setup(false);                                                /* réseau absent */
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.nfiles == 3 && !mm.net);
    mm.page = MM_PAGE_MAIN;
    t = draw();
    CHECK(strstr(t, "seau : absent (192.168.1.10)") != NULL);
    mm.page = MM_PAGE_BROWSE;
    neo_storage_set(NEO_VOL_USB, "Clé USB", NULL, NULL);
    neo_storage_set(NEO_VOL_NET, "Réseau", NULL, NULL);
    mm_key(&mm, MM_KEY_ESC);
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.nfiles == 0 && mm.error && strstr(mm.message, "aucune image"));
}

static void test_menu_tape(void)
{
    static uint8_t w[64];
    static neo_mem_file_t files[] = { { "JEU.WAV", w, sizeof w, 0 }, { "D.IMG", img_b, sizeof img_b, 0 },
                                      { "AUTRE.wav", w, sizeof w, 0 }, { "RAPIDE.TAP", w, sizeof w, 0 },
                                      { "LISTING.HEX", w, sizeof w, 0 } };
    static neo_mem_volume_t vol = { files, 5 };
    setup(false);
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &vol);
    mm.tape = true;
    mm.tape_name = "";
    mm.rec_name = "";
    mm_open(&mm);
    const char *t = draw();
    CHECK(strstr(t, "Cassette") && strstr(t, "pas de bande") && strstr(t, "enregistrer : Entr"));
    mm_key(&mm, '7');
    mm_key(&mm, MM_KEY_DOWN);                                    /* entrée « lecture » */
    CHECK(mm_key(&mm, MM_KEY_DEL).type == MM_ACT_TAPE_EJECT);
    mm_action a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_NONE && mm.page == MM_PAGE_BROWSE && mm.target == MM_TARGET_TAPE);
    CHECK(mm.nfiles == 4 && !strcmp(mm.files[0].name, "AUTRE.wav") && !strcmp(mm.files[1].name, "JEU.WAV") &&
          !strcmp(mm.files[2].name, "LISTING.HEX") && !strcmp(mm.files[3].name, "RAPIDE.TAP"));
    t = draw();
    CHECK(strstr(t, "choisir une bande") && strstr(t, "retirer la bande") && strstr(t, ".tap/.hex"));
    mm_key(&mm, MM_KEY_END);
    mm_key(&mm, MM_KEY_UP);
    mm_key(&mm, MM_KEY_UP);
    a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_TAPE_INSERT && !strcmp(mm.files[a.file].name, "JEU.WAV"));
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 8);
    mm.tape_name = "JEU.WAV"; mm.tape_playing = true; mm.tape_seconds = 75;
    t = draw();
    CHECK(strstr(t, "JEU.WAV") && strstr(t, "1:15"));
    mm_key(&mm, MM_KEY_DOWN);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_TAPE_RECORD);
    mm.rec_name = "K7_001.WAV";
    t = draw();
    CHECK(strstr(t, "K7_001.WAV") && strstr(t, "enregistre "));
    mm_key(&mm, MM_KEY_UP);
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.cursor == 2);                                       /* sur la bande en place */
    mm_key(&mm, MM_KEY_ESC);
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 8);
    mm_key(&mm, MM_KEY_DOWN);                                    /* lecture, enregistrement, puis vitesse */
    mm_key(&mm, MM_KEY_DOWN);
    CHECK(mm.cursor == 10);
    t = draw();
    CHECK(strstr(t, "Lecture : vitesse normale"));
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_TAPE_SPEED && mm.page == MM_PAGE_MAIN);
    CHECK(mm_key(&mm, MM_KEY_RIGHT).type == MM_ACT_TAPE_SPEED);
    CHECK(mm_key(&mm, MM_KEY_DEL).type == MM_ACT_NONE);
    mm.tape_half = true;
    t = draw();
    CHECK(strstr(t, "Lecture : demi-vitesse (K7 d'"));
    CHECK(strstr(t, ".tap/.hex en RAM"));                        /* l'aide reste affichée */
    mm_key(&mm, MM_KEY_DOWN);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_NONE && mm.page == MM_PAGE_GAMES);   /* puis les jeux */
}

static void test_menu_keyboard(void)
{
    setup(false);
    mm.disks = NULL;
    mm.keyboard = true;
    mm_open(&mm);
    const char *t = draw();
    CHECK(strstr(t, "Clavier :") && strstr(t, "QWERTY (US)"));
    mm_key(&mm, MM_KEY_DOWN);                                    /* Jeux, jeux de la clé, Réseau, puis Clavier */
    mm_key(&mm, MM_KEY_DOWN);
    mm_key(&mm, MM_KEY_DOWN);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_KEYBOARD);
    mm.azerty = true;
    t = draw();
    CHECK(strstr(t, "AZERTY (fran") != NULL);
}

/* Toutes les entrées présentes (variante Colour VDU avec cassette, clavier et jeux). */
static void test_menu_full(void)
{
    setup(false);
    mm.tape = true;
    mm.tape_name = "";
    mm.rec_name = "";
    mm.keyboard = true;
    mm_open(&mm);
    mm_key(&mm, MM_KEY_END);
    CHECK(mm.cursor == 17);                                      /* 8 unités et 10 autres entrées */
    const char *t = draw();
    CHECK(strstr(t, "Disquettes TANDOS") && strstr(t, "Cassette") && strstr(t, "Clavier :") && strstr(t, "Reprendre"));
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_RESUME);
    mm_key(&mm, MM_KEY_UP);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_RESET);
}

static void test_menu_game_files(void)
{
    static uint8_t g[16];
    static neo_mem_file_t files[] = { { "ZAP.M65", g, sizeof g, 0 }, { "D.IMG", img_b, sizeof img_b, 0 },
                                      { "ALPHA.dmp", g, sizeof g, 0 }, { "K7.WAV", g, sizeof g, 0 } };
    static neo_mem_volume_t vol = { files, 4 };
    setup(true);
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &vol);
    static neo_mem_file_t nf[] = { { "NET.M65", g, sizeof g, 0 } };
    static neo_mem_volume_t nv = { nf, 1 };
    neo_storage_set(NEO_VOL_NET, "Réseau", &neo_storage_mem_ops, &nv);
    mm.disks = NULL;
    mm_open(&mm);
    mm_key(&mm, MM_KEY_DOWN);                                    /* Jeux intégrés, puis jeux de la clé */
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_NONE && mm.target == MM_TARGET_GAMES);
    CHECK(mm.nfiles == 3 && !strcmp(mm.files[0].name, "ALPHA.dmp") && !strcmp(mm.files[1].name, "ZAP.M65") &&
          !strcmp(mm.files[2].name, "net:/NET.M65"));
    CHECK(mm.cursor == 1);
    const char *t = draw();
    CHECK(strstr(t, "choisir un instantan") && strstr(t, "(retour)") && strstr(t, "ZAP.M65") && !strstr(t, "D.IMG"));
    mm_key(&mm, 'n');
    mm_action a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_GAME_FILE && !strcmp(mm.files[a.file].name, "net:/NET.M65"));
    CHECK(mm.page == MM_PAGE_MAIN && mm.cursor == 1);
    mm_key(&mm, MM_KEY_ENTER);
    mm_key(&mm, MM_KEY_HOME);
    CHECK(mm_key(&mm, MM_KEY_ENTER).type == MM_ACT_NONE && mm.page == MM_PAGE_MAIN);   /* (retour) */
}

static void test_menu_many_files(void)
{
    static neo_mem_file_t many[40];
    static char names[40][16];
    for (int i = 0; i < 40; i++) {
        snprintf(names[i], sizeof names[i], "D%02d.IMG", 39 - i);
        many[i] = (neo_mem_file_t){ names[i], img_b, sizeof img_b, 0 };
    }
    static neo_mem_volume_t vol = { many, 40 };
    setup(false);
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &vol);
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.nfiles == 40 && !strcmp(mm.files[0].name, "D00.IMG") && !strcmp(mm.files[39].name, "D39.IMG"));
    mm_key(&mm, MM_KEY_END);
    CHECK(mm.cursor == 40 && mm.scroll == 40 - MM_VISIBLE + 1);
    const char *t = draw();
    CHECK(strstr(t, "D39.IMG") && !strstr(t, "D00.IMG") && strstr(t, "/ 41"));
    mm_key(&mm, MM_KEY_PGUP);
    CHECK(mm.cursor == 40 - MM_VISIBLE);
    mm_key(&mm, MM_KEY_DOWN);
    mm_key(&mm, MM_KEY_HOME);
    CHECK(mm.cursor == 0 && mm.scroll == 0);
}

static void test_wav(void)
{
    static uint8_t buf[8192];
    static neo_mem_file_t files[] = { { "K7.WAV", buf, 0, sizeof buf } };
    static neo_mem_volume_t vol = { files, 1 };
    neo_storage_set(NEO_VOL_USB, "Clé USB", &neo_storage_mem_ops, &vol);
    neo_file_t f;
    wv_writer w;
    CHECK(neo_file_open(&f, NEO_VOL_USB, "K7.WAV", NEO_WRITE | NEO_CREATE));
    CHECK(wv_create(&w, neo_file_write_cb, &f, 44100));
    for (int i = 0; i < 1000; i++) wv_put(&w, (int16_t)(i * 30 - 15000));
    CHECK(wv_close(&w) && w.count == 1000);
    neo_file_close(&f);
    CHECK(files[0].size == 44 + 2000);
    wv_reader r;
    int16_t v;
    CHECK(neo_file_open(&f, NEO_VOL_USB, "K7.WAV", NEO_READ));
    CHECK(wv_open(&r, neo_file_read_cb, &f, f.size) && r.rate == 44100 && r.count == 1000 && r.bits == 16);
    bool ok = true;
    for (int i = 0; i < 1000; i++) ok = ok && wv_sample(&r, (uint32_t)i, &v) && v == i * 30 - 15000;
    CHECK(ok);
    CHECK(wv_sample(&r, 999, &v) && wv_sample(&r, 3, &v) && v == 3 * 30 - 15000);   /* retour en arrière */
    CHECK(!wv_sample(&r, 1000, &v));
    neo_file_close(&f);

    /* 8 bits stéréo, morceau inconnu avant « data », longueur de données au-delà du fichier */
    static uint8_t w8[100];
    memset(w8, 0, sizeof w8);
    memcpy(w8, "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\x22\x56\0\0\0\0\0\0\x02\0\x08\0LIST\x02\0\0\0abdata\xFF\0\0\0", 54);
    for (int i = 54; i < 100; i += 2) { w8[i] = (uint8_t)(i < 70 ? 0xFF : 0x00); w8[i + 1] = 0x80; }
    files[0] = (neo_mem_file_t){ "K7.WAV", w8, sizeof w8, 0 };
    CHECK(neo_file_open(&f, NEO_VOL_USB, "K7.WAV", NEO_READ));
    CHECK(wv_open(&r, neo_file_read_cb, &f, f.size) && r.rate == 22050 && r.bits == 8 && r.count == 23);
    CHECK(wv_sample(&r, 0, &v) && v == (0xFF - 128) * 256 && wv_sample(&r, 22, &v) && v == -128 * 256);
    neo_file_close(&f);
    static uint8_t junk[64] = "RIFF....WAVEfmt ";
    files[0] = (neo_mem_file_t){ "K7.WAV", junk, sizeof junk, 0 };
    CHECK(neo_file_open(&f, NEO_VOL_USB, "K7.WAV", NEO_READ));
    CHECK(!wv_open(&r, neo_file_read_cb, &f, f.size));
    neo_file_close(&f);
    /* Fréquence au-delà de WV_RATE_MAX : la cassette ne saurait pas la suivre. */
    files[0] = (neo_mem_file_t){ "K7.WAV", w8, sizeof w8, 0 };
    w8[24] = 0x41; w8[25] = 0x42; w8[26] = 0x0F;                       /* 1 000 001 */
    CHECK(neo_file_open(&f, NEO_VOL_USB, "K7.WAV", NEO_READ));
    CHECK(!wv_open(&r, neo_file_read_cb, &f, f.size));
    w8[24] = 0x40;                                                     /* 1 000 000 : acceptée */
    CHECK(wv_open(&r, neo_file_read_cb, &f, f.size) && r.rate == 1000000);
    neo_file_close(&f);
}

static void type_text(const char *x) { for (; *x; x++) mm_key(&mm, *x); }

/* Page Réseau (osd_netcfg.h du socle) : ouverture, saisie, enregistrement, annulation, recherche */
static void test_menu_net(void)
{
    setup(true);
    static const char *cfg_old = "# test\nreseau=ancien\nwifi=A\nclavier=azerty\n";
    mm.cfg = cfg_old;
    mm_key(&mm, MM_KEY_HOME);
    mm_key(&mm, MM_KEY_UP);
    mm_key(&mm, MM_KEY_UP);
    mm_key(&mm, MM_KEY_UP);
    mm_key(&mm, MM_KEY_UP);                                 /* resume, reset, rescan, Réseau */
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.page == MM_PAGE_NET);
    CHECK(!strcmp(mm.nc.server, "ancien") && !strcmp(mm.nc.ssid, "A"));
    const char *t = draw();
    CHECK(strstr(t, "ancien") != NULL);
    /* serveur : tout effacer puis saisir ; Entrée passe au Wi-Fi */
    for (int i = 0; i < 10; i++) mm_key(&mm, MM_KEY_BS);
    type_text("tnfs.exemple:16384");
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(mm.nc.field == OSD_NETCFG_F_SSID);
    mm_key(&mm, 0x2B | 0x100);                             /* Tab : mot de passe */
    type_text("mot de passe");                             /* espaces acceptés */
    mm_key(&mm, MM_KEY_DOWN);
    CHECK(mm.nc.field == OSD_NETCFG_F_SAVE);
    mm_action a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_NET_SAVE && mm.page == MM_PAGE_MAIN);
    static char out[512];
    CHECK(osd_netcfg_merge(&mm.nc, cfg_old, out, sizeof out) > 0);
    if (getenv("MM_DEBUG")) printf("%s\n", out);
    CHECK(strstr(out, "reseau=tnfs.exemple:16384") && strstr(out, "wifi_mdp=mot de passe") && strstr(out, "clavier=azerty"));
    /* serveur mal formé : pas d'enregistrement, message dans la page */
    mm.page = MM_PAGE_NET;
    osd_netcfg_load(&mm.nc, "reseau=a:99999\n");
    mm_key(&mm, MM_KEY_UP);                                /* champ Enregistrer */
    a = mm_key(&mm, MM_KEY_ENTER);
    CHECK(a.type == MM_ACT_NONE && mm.page == MM_PAGE_NET && mm.nc.error != NULL);
    /* Échap : abandon, retour au menu principal */
    a = mm_key(&mm, MM_KEY_ESC);
    CHECK(a.type == MM_ACT_NONE && mm.page == MM_PAGE_MAIN);
    /* recherche : Entrée sur le champ Wi-Fi la demande */
    mm.page = MM_PAGE_NET;
    osd_netcfg_load(&mm.nc, "");
    mm_key(&mm, MM_KEY_DOWN);
    mm_key(&mm, MM_KEY_ENTER);
    CHECK(osd_netcfg_scan_pending(&mm.nc));
    CHECK(strstr(draw(), "Recherche") != NULL);
    neo_wifi_ap_t ap[2] = { { "Maison", -40, false }, { "Cafe", -70, true } };
    osd_netcfg_set_aps(&mm.nc, ap, 2);
    CHECK(!osd_netcfg_scan_pending(&mm.nc) && mm.nc.listing);
}

/* Écriture sur deux tampons : mêmes octets que wv_service soit appelée ou non, et à n'importe quel moment ; avec
 * elle, wv_put n'écrit jamais. */
typedef struct { uint8_t d[44 + 40000]; uint32_t size; int writes, fail_at; bool in_put, wrote_in_put; } wv_sink;

static bool sink_write(void *ctx, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    wv_sink *k = ctx;
    if (k->in_put) k->wrote_in_put = true;
    if (++k->writes == k->fail_at || offset + len > sizeof k->d) return false;
    memcpy(k->d + offset, buf, len);
    if (offset + len > k->size) k->size = offset + len;
    return true;
}

static void test_wav_buffers(void)
{
    static wv_sink ref, k;
    static wv_writer w;
    const int n[] = { 0, 1, 2047, 2048, 2049, 4096, 10000, 20000 };
    const int every[] = { 0, 1, 441, 2048, 3000, 5000 };    /* 0 : jamais ; 441 : un lot de 20 ms */
    for (unsigned a = 0; a < sizeof n / sizeof *n; a++) {
        for (unsigned b = 0; b < sizeof every / sizeof *every; b++) {
            memset(&k, 0, sizeof k);
            CHECK(wv_create(&w, sink_write, &k, 22050));
            for (int i = 0; i < n[a]; i++) {
                k.in_put = true;
                wv_put(&w, (int16_t)(i * 7919));
                k.in_put = false;
                if (every[b] && (i + 1) % every[b] == 0) CHECK(wv_service(&w));
            }
            CHECK(wv_close(&w) && w.count == (uint32_t)n[a] && k.size == 44 + 2 * (uint32_t)n[a]);
            bool ok = true;
            for (int i = 0; i < n[a]; i++)
                ok = ok && (int16_t)(k.d[44 + 2 * i] | k.d[45 + 2 * i] << 8) == (int16_t)(i * 7919);
            CHECK(ok);
            if (b == 0) ref = k;
            else CHECK(k.size == ref.size && !memcmp(k.d, ref.d, k.size));
            if (every[b] && every[b] <= 2048) CHECK(!k.wrote_in_put);
        }
    }
    /* Échec d'écriture signalé par wv_service puis wv_close ; plus aucune écriture ensuite */
    memset(&k, 0, sizeof k);
    k.fail_at = 2;                                          /* l'en-tête passe, le premier tampon échoue */
    CHECK(wv_create(&w, sink_write, &k, 22050));
    for (int i = 0; i < 2048; i++) wv_put(&w, 1);
    CHECK(!wv_service(&w));
    for (int i = 0; i < 6000; i++) wv_put(&w, 1);
    CHECK(!wv_service(&w) && !wv_close(&w) && k.writes == 2);
}

int main(void)
{
    test_disks();
    test_config();
    test_config_limits();
    test_menu_main();
    test_menu_browse();
    test_menu_many_files();
    test_menu_tape();
    test_menu_keyboard();
    test_menu_full();
    test_menu_game_files();
    test_menu_net();
    test_wav();
    test_wav_buffers();
    printf("---- menu : %d vérification(s) réussie(s), %d échec(s)\n", passes, failures);
    return failures ? EXIT_FAILURE : EXIT_SUCCESS;
}
