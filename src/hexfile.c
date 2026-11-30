/* SPDX-License-Identifier: EUPL-1.2 */
#include "hexfile.h"

#include <string.h>

typedef struct {
    mt_machine *m;
    bool        write;              /* seconde passe */
    bool        inside;
    hex_info   *info;
} hex_pass;

static int digit(char c)
{
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
}

static bool blank(char c) { return c == ' ' || c == '\t' || c == '\r'; }

static bool in_ram(const mt_machine *m, uint32_t a)
{
    return a < m->ram_size || (m->tanram && a >= 0x2000 && a < MT_RAM_MAX);
}

/* `s` : ligne sans fin de ligne, `n` caractères ; `cut` : plus longue que le tampon. */
static hex_status hex_line(hex_pass *p, const char *s, int n, bool cut)
{
    while (n && blank(s[n - 1])) n--;
    while (n && blank(*s)) s++, n--;
    if (n == 1 && (*s == '{' || *s == '}')) {
        bool open = *s == '{';
        if (open == p->inside) return HEX_ERR_SYNTAX;
        p->inside = open;
        return HEX_OK;
    }
    if (!p->inside || !n || (n >= 2 && s[0] == '/' && s[1] == '/')) return HEX_OK;

    uint32_t addr = 0;
    if (n < 7) return HEX_ERR_SYNTAX;
    for (int i = 0; i < 4; i++) {
        int d = digit(s[i]);
        if (d < 0) return HEX_ERR_SYNTAX;
        addr = addr << 4 | (uint32_t)d;
    }
    int i = 4, count = 0;
    while (i + 2 < n && s[i] == ' ' && digit(s[i + 1]) >= 0 && digit(s[i + 2]) >= 0 &&
           (i + 3 == n || s[i + 3] == ' ' || s[i + 3] == '\t')) {
        if (!in_ram(p->m, addr)) return HEX_ERR_RAM;
        if (p->write) {
            mt_write(p->m, (uint16_t)addr, (uint8_t)(digit(s[i + 1]) << 4 | digit(s[i + 2])));
            if (!p->info->bytes || addr < p->info->first) p->info->first = (uint16_t)addr;
            if (!p->info->bytes || addr > p->info->last) p->info->last = (uint16_t)addr;
        }
        p->info->bytes++;
        addr++;
        count++;
        i += 3;
    }
    if (!count) return HEX_ERR_SYNTAX;
    if (i == n) return cut ? HEX_ERR_SYNTAX : HEX_OK;      /* ligne coupée au milieu des octets */
    return s[i] == '\t' ? HEX_OK : HEX_ERR_SYNTAX;          /* commentaire après une tabulation seulement */
}

static hex_status hex_run(hex_pass *p, hex_read_fn read, void *ctx, uint32_t size)
{
    uint8_t buf[256];
    char line[HEX_LINE_MAX];
    int n = 0;
    bool cut = false;
    p->inside = false;
    p->info->line = 1;
    for (uint32_t off = 0; off < size;) {
        uint32_t k = size - off < sizeof buf ? size - off : (uint32_t)sizeof buf;
        if (!read(ctx, off, buf, k)) return HEX_ERR_READ;
        for (uint32_t i = 0; i < k; i++) {
            if (buf[i] != '\n') {
                if (n < HEX_LINE_MAX) line[n++] = (char)buf[i];
                else cut = true;
                continue;
            }
            hex_status st = hex_line(p, line, n, cut);
            if (st != HEX_OK) return st;
            p->info->line++;
            n = 0;
            cut = false;
        }
        off += k;
    }
    hex_status st = hex_line(p, line, n, cut);             /* dernière ligne sans « \n » */
    if (st != HEX_OK) return st;
    if (p->inside) return HEX_ERR_UNCLOSED;
    return p->info->bytes ? HEX_OK : HEX_ERR_EMPTY;
}

hex_status hex_load_stream(mt_machine *m, hex_read_fn read, void *ctx, uint32_t size, hex_info *info)
{
    memset(info, 0, sizeof *info);
    hex_pass p = { m, false, false, info };
    hex_status st = hex_run(&p, read, ctx, size);
    if (st != HEX_OK) return st;
    info->bytes = 0;
    p.write = true;
    return hex_run(&p, read, ctx, size);
}

const char *hex_status_text(hex_status s)
{
    switch (s) {
    case HEX_OK:           return "chargé";
    case HEX_ERR_READ:     return "lecture impossible";
    case HEX_ERR_SYNTAX:   return "ligne incorrecte";
    case HEX_ERR_UNCLOSED: return "bloc non fermé";
    case HEX_ERR_EMPTY:    return "aucun octet";
    default:               return "hors de la RAM";
    }
}
