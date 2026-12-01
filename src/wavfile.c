/* SPDX-License-Identifier: EUPL-1.2 */
#include "wavfile.h"

#include <string.h>

/* wv_sample est appelée à 20 kHz pendant la lecture d'une cassette : en RAM sur le RP2040. */
#ifdef MT_PICO
#define WV_HOT __attribute__((section(".time_critical.wav")))
#else
#define WV_HOT
#endif

static uint32_t le(const uint8_t *p, int n)
{
    uint32_t v = 0;
    for (int i = n - 1; i >= 0; i--) v = v << 8 | p[i];
    return v;
}

static void put_le(uint8_t *p, uint32_t v, int n)
{
    for (int i = 0; i < n; i++) p[i] = (uint8_t)(v >> (8 * i));
}

bool wv_open(wv_reader *r, wv_read_fn read, void *ctx, uint32_t size)
{
    memset(r, 0, sizeof *r);
    r->read = read;
    r->ctx = ctx;
    uint8_t h[12], c[8], fmt[16];
    if (size < 44 || !read(ctx, 0, h, 12) || memcmp(h, "RIFF", 4) || memcmp(h + 8, "WAVE", 4)) return false;
    uint32_t off = 12, channels = 0;
    while (off + 8 <= size && read(ctx, off, c, 8)) {
        uint32_t n = le(c + 4, 4);
        off += 8;
        if (!memcmp(c, "fmt ", 4)) {
            if (n < 16 || !read(ctx, off, fmt, 16) || le(fmt, 2) != 1) return false;   /* PCM seulement */
            channels = le(fmt + 2, 2);
            r->rate = le(fmt + 4, 4);
            r->bits = (uint16_t)le(fmt + 14, 2);
        } else if (!memcmp(c, "data", 4)) {
            if (!r->rate || r->rate > WV_RATE_MAX || !channels || (r->bits != 8 && r->bits != 16)) return false;
            r->frame = (uint16_t)(channels * r->bits / 8);
            if (n > size - off) n = size - off;         /* en-tête d'un enregistrement interrompu */
            r->data = off;
            r->count = n / r->frame;
            return true;
        }
        off += n + (n & 1);
    }
    return false;
}

WV_HOT bool wv_sample(void *ctx, uint32_t index, int16_t *sample)
{
    wv_reader *r = ctx;
    if (index >= r->count || r->failed) return false;
    if (index < r->buf_first || index >= r->buf_first + r->buf_n) {
        uint8_t raw[WV_BUF * 4];                        /* au plus 4 octets par échantillon (16 bits stéréo) */
        uint32_t n = r->count - index < WV_BUF ? r->count - index : WV_BUF;
        uint32_t frames = (uint32_t)sizeof raw / r->frame;
        if (n > frames) n = frames;
        if (!r->read(r->ctx, r->data + index * r->frame, raw, n * r->frame)) { r->failed = true; return false; }
        for (uint32_t i = 0; i < n; i++) {
            const uint8_t *p = raw + i * r->frame;
            r->buf[i] = r->bits == 8 ? (int16_t)((p[0] - 128) * 256) : (int16_t)le(p, 2);
        }
        r->buf_first = index;
        r->buf_n = n;
    }
    *sample = r->buf[index - r->buf_first];
    return true;
}

static void header(uint8_t *h, uint32_t rate, uint32_t samples)
{
    memcpy(h, "RIFF", 4);
    put_le(h + 4, 36 + samples * 2, 4);
    memcpy(h + 8, "WAVEfmt ", 8);
    put_le(h + 16, 16, 4);
    put_le(h + 20, 1, 2);                   /* PCM */
    put_le(h + 22, 1, 2);                   /* mono */
    put_le(h + 24, rate, 4);
    put_le(h + 28, rate * 2, 4);
    put_le(h + 32, 2, 2);
    put_le(h + 34, 16, 2);
    memcpy(h + 36, "data", 4);
    put_le(h + 40, samples * 2, 4);
}

bool wv_create(wv_writer *w, wv_write_fn write, void *ctx, uint32_t rate)
{
    memset(w, 0, sizeof *w);
    w->write = write;
    w->ctx = ctx;
    w->rate = rate;
    uint8_t h[44];
    header(h, rate, 0);
    w->failed = !write(ctx, 0, h, 44);
    return !w->failed;
}

static void write_pending(wv_writer *w)
{
    if (!w->pending) return;
    if (!w->failed) w->failed = !w->write(w->ctx, w->pending_offset, w->buf[w->active ^ 1], WV_WBUF);
    w->pending = false;
}

void wv_put(void *ctx, int16_t sample)
{
    wv_writer *w = ctx;
    put_le(w->buf[w->active] + w->buf_n, (uint16_t)sample, 2);
    w->buf_n += 2;
    w->count++;
    if (w->buf_n == WV_WBUF) {
        write_pending(w);                       /* wv_service pas appelée à temps */
        w->pending_offset = 44 + w->count * 2 - WV_WBUF;
        w->pending = true;
        w->active ^= 1;
        w->buf_n = 0;
    }
}

bool wv_service(wv_writer *w)
{
    write_pending(w);
    return !w->failed;
}

bool wv_close(wv_writer *w)
{
    write_pending(w);
    if (w->buf_n && !w->failed)
        w->failed = !w->write(w->ctx, 44 + w->count * 2 - w->buf_n, w->buf[w->active], w->buf_n);
    w->buf_n = 0;
    uint8_t h[44];
    header(h, w->rate, w->count);
    if (!w->failed) w->failed = !w->write(w->ctx, 0, h, 44);
    return !w->failed;
}
