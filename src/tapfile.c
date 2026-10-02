/* SPDX-License-Identifier: EUPL-1.2 */
#include "tapfile.h"

bool tap_parse(const uint8_t h[TAP_HEADER], uint32_t size, tap_info *info)
{
    for (int i = 0; i < 8; i++) info->name[i] = (char)(h[i] >= 0x20 && h[i] < 0x7F ? h[i] : '?');
    info->name[8] = 0;
    info->end = (uint16_t)(h[8] << 8 | h[9]);
    info->start = (uint16_t)(h[10] << 8 | h[11]);
    return info->end >= info->start && size == TAP_HEADER + (uint32_t)(info->end - info->start) + 1;
}

bool tap_load_stream(mt_machine *m, tap_read_fn read, void *ctx, uint32_t size, tap_info *info)
{
    uint8_t buf[256];
    if (size < TAP_HEADER || !read(ctx, 0, buf, TAP_HEADER) || !tap_parse(buf, size, info)) return false;
    uint32_t n = (uint32_t)(info->end - info->start) + 1;
    for (uint32_t off = 0; off < n;) {
        uint32_t k = n - off < sizeof buf ? n - off : (uint32_t)sizeof buf;
        if (!read(ctx, TAP_HEADER + off, buf, k)) return false;
        for (uint32_t i = 0; i < k; i++) mt_write(m, (uint16_t)(info->start + off + i), buf[i]);
        off += k;
    }
    return true;
}
