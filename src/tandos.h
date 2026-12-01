/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Carte TANDOS (MAME tandos.cpp ; manuel TANDOS-R) : contrôleur de disquettes WD1793 / FD1793.
 *   $A800-$AFFF  ROM DBASIC (moitié haute de l'EPROM 2732 : le décodage ignore A12)
 *   $B000-$B7FF  ROM TANDOS (moitié basse)
 *   $B800-$BBFF  1 Ko de RAM
 *   $BF90-$BF93  WD1793 : état/commande, piste, secteur, donnée
 *   $BF94/$BF96  lecture : état de la carte (bit 7 DRQ, bit 6 tête chargée, bits 5-1 = contrôle, bit 0 INTRQ)
 *                écriture : contrôle (bit 0 IRQ permise, bits 2-3 lecteur, bit 4 face, bit 5 densité,
 *                bit 6 chargement de tête, bit 7 DRQ vers SO permis)
 * $A800-$BBFF inhibe la RAM système. WD1793 : wd1793.h du socle (reload-emulator, zlib).
 * Unités logiques TANDOS 0-7 = lecteur x 2 + face (table de la ROM en $B1CB ; geo255 fait de même) : chaque
 * unité est une image .img simple face (secteurs de 256 octets, 9 ou 10 par piste) ; les deux unités d'un
 * lecteur forment pour le WD1793 un disque MFM_DISK virtuel double face. Unité absente : lecteur non prêt.
 * Non câblé : DRQ -> SO du 6502 (la broche SOB du W65C02 n'est pas reliée au RP2040 sur le Neo6502 ;
 * la ROM TANDOS interroge le bit 7 de $BF94) ; bus IEEE-488 (TMS9914, $BF98-$BF9F : lu $FF).
 */
#ifndef TANDOS_H
#define TANDOS_H

#include <stdbool.h>
#include <stdint.h>

#include "devices/wd1793.h"

#define TD_ROM_SIZE   0x1000
#define TD_DRIVES     4
#define TD_UNITS      8                 /* lecteur x 2 + face */
#define TD_MIN_TRACKS 35
#define TD_MAX_TRACKS 80
#define TD_HLD_CYCLES (15u * 150000u)     /* 15 tours d'index à 300 tr/min (200 ms), à 750 kHz */

typedef struct {
    bool      present;
    oric_dsk_read_t  read;      /* accès en flux à l'image .img (signature d'oric_dsk / neo_storage) */
    oric_dsk_write_t write;     /* NULL : protégée en écriture */
    void     *ctx;
    uint8_t  *mem;              /* image en mémoire (td_insert_mem) */
    bool      failed;           /* une lecture ou une écriture a échoué */
    uint32_t  size;
    int       tracks, spt;
    bool      write_protected;
    bool      modified;
} td_image;

struct tandos;

typedef struct {
    struct tandos *card;
    td_image  side[2];          /* unités 2d et 2d+1 */
    int       tracks;           /* pistes du disque virtuel : toute la course de la tête (WD1793_MAX_HEAD_POS + 1) */
    bool      open;             /* disque virtuel présenté au WD1793 */
} td_drive;

typedef struct tandos {
    uint8_t   rom[TD_ROM_SIZE];
    uint8_t   ram[0x400];
    uint8_t   control;
    wd1793_t  fdc;
    td_drive  drv[TD_DRIVES];
    uint8_t   us_acc;           /* 4/3 µs par cycle de 750 kHz */
    bool      hld;              /* sortie HLD du WD1793 (tête chargée), lue en $BF94 bit 6 */
    uint8_t   last_cmd;         /* dernière commande du WD1793 */
    uint32_t  hld_idle;         /* cycles sans commande : la tête se décharge après 15 tours */
    /* Données de la dernière piste lue : seuls les secteurs modifiés sont réécrits (clé USB, réseau). */
    const td_image *shadow_img;
    int       shadow_track;
    uint8_t   shadow[10 * 256];
} tandos;

void    td_init(tandos *t, const uint8_t *rom);
void    td_reset(tandos *t);
uint8_t td_peek(const tandos *t, uint16_t addr);
uint8_t td_read(tandos *t, uint16_t addr);
void    td_write(tandos *t, uint16_t addr, uint8_t value);
void    td_tick(tandos *t);                         /* un cycle de 750 kHz */

/* En ligne : appelées par la boucle du bus du RP2040. */
static inline bool td_owns(uint16_t addr)           /* $A800-$BBFF, $BF90-$BF9F */
{
    return (addr >= 0xA800 && addr < 0xBC00) || (addr & 0xFFF0) == 0xBF90;
}

static inline bool td_irq(const tandos *t)
{
    return (t->control & 1) && t->fdc.intrq;
}

/* Insère une image .img brute (35 à 80 pistes de `sectors` secteurs de 256 octets numérotés depuis 1 ;
 * sectors = 0 : 10, sinon 9, d'après la taille) ; false si la taille ne correspond à aucune géométrie.
 * Lue et écrite en flux, secteur par secteur (td_insert_mem : en mémoire, en place). FORMAT de TANDOS 65 v1.0 écrit 9 secteurs FM par piste. */
bool    td_insert(tandos *t, int unit, uint32_t size, int sectors, oric_dsk_read_t read, oric_dsk_write_t write, void *ctx);
bool    td_insert_mem(tandos *t, int unit, uint8_t *data, uint32_t size, int sectors, bool write_protected);
/* Géométrie d'une image de `size` octets (0 : aucune) ; sectors = 0 : d'après la taille. */
int     td_geometry(uint32_t size, int sectors);
void    td_eject(tandos *t, int unit);
td_image *td_unit(tandos *t, int unit);

#endif
