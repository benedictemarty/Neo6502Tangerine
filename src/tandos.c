/* SPDX-License-Identifier: EUPL-1.2 */
#define CHIPS_IMPL
#include "tandos.h"

#include <string.h>

/* Appelées par la boucle du bus (td_tick à chaque cycle, td_peek quand le 6502 exécute la ROM de la carte) :
 * en RAM sur le RP2040. */
#ifdef MT_PICO
#define TD_HOT __attribute__((section(".time_critical.tandos")))
#else
#define TD_HOT
#endif

/* ---- Deux images .img vues comme un fichier MFM_DISK double face (oric_dsk.h) : en-tête de 256 octets,
 * pistes de 6 400 octets, face 0 puis face 1 ---- */

static void put_id_and_data(uint8_t *p, int *i, int track, int side, int sector, const uint8_t *data)
{
    uint16_t crc = 0xFFFF;
    for (int k = 0; k < 32; k++) p[(*i)++] = k < 20 ? 0x4E : 0x00;
    const uint8_t id[8] = { 0xA1, 0xA1, 0xA1, 0xFE, (uint8_t)track, (uint8_t)side, (uint8_t)sector, 1 };   /* 256 */
    for (int k = 0; k < 8; k++) { p[(*i)++] = id[k]; crc = oric_dsk_crc(crc, id[k]); }
    p[(*i)++] = (uint8_t)(crc >> 8); p[(*i)++] = (uint8_t)crc;
    for (int k = 0; k < 34; k++) p[(*i)++] = k < 22 ? 0x4E : 0x00;
    crc = 0xFFFF;
    const uint8_t dam[4] = { 0xA1, 0xA1, 0xA1, 0xFB };
    for (int k = 0; k < 4; k++) { p[(*i)++] = dam[k]; crc = oric_dsk_crc(crc, dam[k]); }
    for (int k = 0; k < 256; k++) { p[(*i)++] = data[k]; crc = oric_dsk_crc(crc, data[k]); }
    p[(*i)++] = (uint8_t)(crc >> 8); p[(*i)++] = (uint8_t)crc;
}

static void drive_header(const td_drive *dv, uint8_t *h)
{
    memset(h, 0, ORIC_DSK_HEADER_SIZE);
    memcpy(h, "MFM_DISK", 8);
    h[8] = 2;                                   /* faces */
    h[12] = (uint8_t)dv->tracks;
    h[16] = 1;                                  /* géométrie */
}

/* Piste de l'image d'une face ; NULL si la face est absente ou plus courte (piste sans secteur). */
static td_image *locate(td_drive *dv, uint32_t offset, int *track, int *side)
{
    uint32_t n = (offset - ORIC_DSK_HEADER_SIZE) / ORIC_DSK_TRACK_SIZE;
    *side = (int)(n / (uint32_t)dv->tracks);
    *track = (int)(n % (uint32_t)dv->tracks);
    if (*side > 1) return 0;
    td_image *im = &dv->side[*side];
    return im->present && *track < im->tracks ? im : 0;
}

static bool img_read(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len)
{
    td_drive *dv = ctx;
    if (offset < ORIC_DSK_HEADER_SIZE) {
        uint8_t h[ORIC_DSK_HEADER_SIZE];
        drive_header(dv, h);
        for (uint32_t k = 0; k < len && offset + k < ORIC_DSK_HEADER_SIZE; k++) buf[k] = h[offset + k];
        return true;
    }
    if (len != ORIC_DSK_TRACK_SIZE) return false;
    static const uint8_t zero[256];
    int track, side, i = 0;
    td_image *im = locate(dv, offset, &track, &side);
    if (im) {
        /* Données de la piste lues d'un bloc en fin de tampon ; la piste se construit devant (10 secteurs :
         * 3 380 octets au plus) sans rattraper les données (à partir de 3 840). */
        uint32_t n = (uint32_t)im->spt * 256u;
        uint8_t *data = buf + ORIC_DSK_TRACK_SIZE - n;
        if (!im->read(im->ctx, (uint32_t)track * n, data, n)) { im->failed = true; return false; }
        tandos *t = dv->card;
        memcpy(t->shadow, data, n);
        t->shadow_img = im;
        t->shadow_track = track;
        for (int s = 0; s < im->spt; s++)
            put_id_and_data(buf, &i, track, side, s + 1, data + s * 256);
    } else if (side <= 1 && dv->side[side].present) {
        /* Piste au-delà de l'image : formatée et vide, comme celles que FORMAT écrit après la dernière piste
         * déclarée (il laisse la tête en piste 80 et TANDOS y lit ensuite une adresse : READ ADDRESS) */
        for (int s = 0; s < dv->side[side].spt; s++)
            put_id_and_data(buf, &i, track, side, s + 1, zero);
    }
    while (i < ORIC_DSK_TRACK_SIZE) buf[i++] = 0x4E;
    return true;
}

/* Marque d'adresse en `i` : précédée d'un A1 de synchronisation (MFM) ou d'un 00 de fin d'écart (FM : TANDOS
 * formate en simple densité, sans A1, ce que l'analyse MFM d'oric_dsk.h ne reconnaît pas). */
static bool mark_at(const uint8_t *buf, int i, bool id)
{
    if (i < 1 || (buf[i - 1] != 0xA1 && buf[i - 1] != 0x00)) return false;
    return id ? buf[i] == 0xFE : (buf[i] == 0xFB || buf[i] == 0xF8);
}

/* Piste écrite (écriture de secteur ou formatage) : les secteurs de 256 octets numérotés 1..spt reviennent dans l'image. */
static bool img_write(void *ctx, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    td_drive *dv = ctx;
    if (offset < ORIC_DSK_HEADER_SIZE || len != ORIC_DSK_TRACK_SIZE) return false;
    int track, side;
    td_image *im = locate(dv, offset, &track, &side);
    if (!im) return side <= 1 && dv->side[side].present;   /* piste au-delà de l'image (FORMAT en écrit 81) : perdue */
    if (im->write_protected || !im->write) return false;
    for (int i = 1; i + 7 < ORIC_DSK_TRACK_SIZE; i++) {
        if (!mark_at(buf, i, true)) continue;
        int sector = buf[i + 3], size = buf[i + 4];
        int j = i + 7;
        while (j < ORIC_DSK_TRACK_SIZE && !mark_at(buf, j, false) && !mark_at(buf, j, true)) j++;
        if (j >= ORIC_DSK_TRACK_SIZE || !mark_at(buf, j, false)) { i = j - 1; continue; }
        if (j + 1 + 256 > ORIC_DSK_TRACK_SIZE) break;
        if (size == 1 && sector >= 1 && sector <= im->spt) {
            tandos *t = dv->card;
            uint8_t *copy = t->shadow_img == im && t->shadow_track == track ? t->shadow + (sector - 1) * 256 : 0;
            if (copy && !memcmp(copy, buf + j + 1, 256)) { i = j + 256; continue; }   /* secteur inchangé */
            if (copy) memcpy(copy, buf + j + 1, 256);
            if (!im->write(im->ctx, ((uint32_t)track * (uint32_t)im->spt + (uint32_t)(sector - 1)) * 256u, buf + j + 1, 256)) {
                im->failed = true;
                return false;
            }
            im->modified = true;
        }
        i = j + 256;
    }
    return true;
}

/* ---- Carte ---- */

void td_init(tandos *t, const uint8_t *rom)
{
    memset(t, 0, sizeof *t);
    if (rom) memcpy(t->rom, rom, TD_ROM_SIZE);
    for (int d = 0; d < TD_DRIVES; d++) t->drv[d].card = t;
    wd1793_init(&t->fdc);
    td_reset(t);
}

/* L'unité choisie (lecteur, face) décide de « prêt » et de la protection en écriture du lecteur. */
static void apply_select(tandos *t)
{
    int d = t->fdc.drive, s = t->fdc.side;
    const td_image *im = &t->drv[d].side[s];
    t->fdc.present[d] = t->drv[d].open && im->present;
    t->fdc.disk[d].write_protected = im->write_protected;
}

static void control_w(tandos *t, uint8_t v)
{
    t->control = v;
    wd1793_select(&t->fdc, (v >> 2) & 3, (v >> 4) & 1);
    apply_select(t);
}

void td_reset(tandos *t)
{
    wd1793_reset(&t->fdc);
    control_w(t, 0);                                     /* MAME device_reset : control_w(0) */
    t->us_acc = 0;
    t->hld = false;
    t->hld_idle = 0;
}

static uint8_t status(const tandos *t)
{
    return (uint8_t)((t->control & 0x3E) | (t->fdc.drq ? 0x80 : 0) | (t->hld ? 0x40 : 0) | (t->fdc.intrq ? 1 : 0));
}

TD_HOT uint8_t td_peek(const tandos *t, uint16_t addr)
{
    if (addr >= 0xA800 && addr < 0xB800) return t->rom[addr & 0x0FFF];
    if (addr >= 0xB800 && addr < 0xBC00) return t->ram[addr & 0x03FF];
    switch (addr) {
    case 0xBF90: return t->fdc.status;
    case 0xBF91: return t->fdc.track;
    case 0xBF92: return t->fdc.sector;
    case 0xBF93: return t->fdc.data;
    case 0xBF94: case 0xBF96: return status(t);
    default: return 0xFF;                                /* $BF95/$BF97 interrupteurs GPIB, TMS9914 */
    }
}

TD_HOT uint8_t td_read(tandos *t, uint16_t addr)
{
    if (addr >= 0xBF90 && addr <= 0xBF93)
        return wd1793_read(&t->fdc, (uint8_t)(addr & 3));
    return td_peek(t, addr);
}

void td_write(tandos *t, uint16_t addr, uint8_t value)
{
    if (addr >= 0xB800 && addr < 0xBC00) { t->ram[addr & 0x03FF] = value; return; }
    if (addr >= 0xBF90 && addr <= 0xBF93) {
        if (addr == 0xBF90) {
            /* Après un WRITE TRACK, la piste en cache peut être en FM (sans A1), illisible pour le WD1793 du socle :
             * elle est réécrite dans l'image puis relue sous forme MFM synthétisée. */
            if ((t->last_cmd & 0xF0) == 0xF0 && (value & 0xF0) != 0xD0 && t->fdc.state == WD1793_IDLE)
                oric_dsk_invalidate(&t->fdc.cache, 0);
            t->last_cmd = value;
            /* HLD (MAME wd_fdc) : type I selon le bit h, types II et III la lèvent, Force Interrupt n'y touche pas */
            if (!(value & 0x80)) t->hld = (value & 0x08) != 0;
            else if ((value & 0xF0) != 0xD0) t->hld = true;
            t->hld_idle = 0;
        }
        wd1793_write(&t->fdc, (uint8_t)(addr & 3), value);
        return;
    }
    if (addr == 0xBF94 || addr == 0xBF96) control_w(t, value);
}

TD_HOT void td_tick(tandos *t)
{
    if (t->fdc.state == WD1793_IDLE || t->fdc.state == WD1793_CPU) {   /* rien à faire : ne pas compter */
        t->us_acc = 0;
        if (t->hld && t->fdc.state == WD1793_IDLE && ++t->hld_idle >= TD_HLD_CYCLES)
            t->hld = false;
        return;
    }
    t->us_acc = (uint8_t)(t->us_acc + 4);                 /* 1 cycle = 4/3 µs */
    uint32_t us = 0;
    while (t->us_acc >= 3) { t->us_acc = (uint8_t)(t->us_acc - 3); us++; }
    if (us) wd1793_tick_n(&t->fdc, us);
}

td_image *td_unit(tandos *t, int unit)
{
    return &t->drv[(unit >> 1) & 3].side[unit & 1];
}

/* Présente au WD1793 le disque double face d'un lecteur, à chaque changement d'une de ses unités. */
static bool update_drive(tandos *t, int d)
{
    td_drive *dv = &t->drv[d];
    /* Le disque virtuel couvre toute la course de la tête : FORMAT de TANDOS écrit une piste de plus que le
     * nombre de pistes déclaré (0 à 80 pour 80) et un vrai lecteur l'a physiquement. */
    dv->tracks = WD1793_MAX_HEAD_POS + 1;
    dv->open = false;
    if (!dv->side[0].present && !dv->side[1].present) {
        wd1793_eject(&t->fdc, d);
    } else {
        uint8_t header[ORIC_DSK_HEADER_SIZE];
        drive_header(dv, header);
        dv->open = wd1793_insert_streamed(&t->fdc, d, header,
                                          ORIC_DSK_HEADER_SIZE + 2u * (uint32_t)dv->tracks * ORIC_DSK_TRACK_SIZE,
                                          img_read, img_write, dv);
    }
    t->fdc.present[d] = false;
    apply_select(t);
    return dv->open;
}

int td_geometry(uint32_t size, int sectors)
{
    /* Sans géométrie imposée, déduite de la taille comme geo255/microtan65 (infer_geometry) : 10 secteurs
     * d'abord, puis 9, 35 à 80 pistes. Ambiguïté : 80 x 9 secteurs (184 320 octets) se lit comme 72 x 10. */
    for (int n = 10; n >= 9; n--) {
        uint32_t track_bytes = (uint32_t)n * 256u;
        if ((!sectors || n == sectors) && size % track_bytes == 0 && size / track_bytes >= TD_MIN_TRACKS &&
            size / track_bytes <= TD_MAX_TRACKS)
            return n;
    }
    return 0;
}

bool td_insert(tandos *t, int unit, uint32_t size, int sectors, oric_dsk_read_t read, oric_dsk_write_t write, void *ctx)
{
    int spt = td_geometry(size, sectors);
    if (!spt || !read) return false;
    wd1793_flush(&t->fdc);
    td_image *im = td_unit(t, unit);
    if (t->shadow_img == im) t->shadow_img = 0;
    memset(im, 0, sizeof *im);
    im->present = true;
    im->read = read;
    im->write = write;
    im->ctx = ctx;
    im->size = size;
    im->spt = spt;
    im->tracks = (int)(size / (uint32_t)(spt * 256));
    im->write_protected = write == 0;
    return update_drive(t, (unit >> 1) & 3);
}

static bool mem_read(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len)
{
    const td_image *im = ctx;
    if (offset + len > im->size) return false;
    memcpy(buf, im->mem + offset, len);
    return true;
}

static bool mem_write(void *ctx, uint32_t offset, const uint8_t *buf, uint32_t len)
{
    td_image *im = ctx;
    if (offset + len > im->size) return false;
    memcpy(im->mem + offset, buf, len);
    return true;
}

bool td_insert_mem(tandos *t, int unit, uint8_t *data, uint32_t size, int sectors, bool write_protected)
{
    td_image *im = td_unit(t, unit);
    if (!td_insert(t, unit, size, sectors, mem_read, write_protected ? 0 : mem_write, im)) return false;
    im->mem = data;
    return true;
}

void td_eject(tandos *t, int unit)
{
    wd1793_flush(&t->fdc);
    td_unit(t, unit)->present = false;
    if (t->shadow_img == td_unit(t, unit)) t->shadow_img = 0;
    update_drive(t, (unit >> 1) & 3);
}
