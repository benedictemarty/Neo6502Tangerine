/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Fichiers WAV PCM en flux pour la cassette : lecture par échantillon (première voie, 8 ou 16 bits, avec un
 * tampon de 256 échantillons pour la lecture séquentielle) et écriture 16 bits mono tamponnée. L'accès au
 * fichier passe par des rappels à position (signature d'oric_dsk / neo_storage : neo_file_read_cb…).
 */
#ifndef WAVFILE_H
#define WAVFILE_H

#include <stdbool.h>
#include <stdint.h>

typedef bool (*wv_read_fn)(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len);
typedef bool (*wv_write_fn)(void *ctx, uint32_t offset, const uint8_t *buf, uint32_t len);

#define WV_BUF  256                 /* lecture : échantillons */
#define WV_RATE_MAX 1000000u        /* fréquence refusée au-delà (cassette : TP_RATE_MAX) */
#define WV_WBUF 4096                /* écriture : octets (la clé est synchronisée à chaque écriture) */

typedef struct {
    wv_read_fn read;
    void      *ctx;
    uint32_t   data, count, rate;   /* début des données, nombre d'échantillons, fréquence */
    uint16_t   bits, frame;
    int16_t    buf[WV_BUF];
    uint32_t   buf_first, buf_n;
    bool       failed;
} wv_reader;

typedef struct {
    wv_write_fn write;
    void       *ctx;
    uint32_t    rate, count;
    uint8_t     buf[WV_WBUF];
    uint32_t    buf_n;
    bool        failed;
} wv_writer;

/* Lit l'en-tête (RIFF/WAVE, fmt PCM 8 ou 16 bits) ; false si le fichier n'en est pas un. */
bool wv_open(wv_reader *r, wv_read_fn read, void *ctx, uint32_t size);
/* Rappel de lecture de la cassette (tp_read_fn) : ctx = wv_reader. */
bool wv_sample(void *ctx, uint32_t index, int16_t *sample);

bool wv_create(wv_writer *w, wv_write_fn write, void *ctx, uint32_t rate);
/* Rappel d'écriture de la cassette (tp_write_fn) : ctx = wv_writer. */
void wv_put(void *ctx, int16_t sample);
/* Vide le tampon et écrit les tailles définitives dans l'en-tête. */
bool wv_close(wv_writer *w);

#endif
