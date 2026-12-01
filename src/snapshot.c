/* SPDX-License-Identifier: EUPL-1.2 */
#include "snapshot.h"

#define M65_TAIL (16 + 16 + 16 + 1 + 1 + 16 + 16 + 64 + 7)   /* VIA, VIA, E/S, $BC04, chunky, AY, AY, bits, CPU */
#define M65_HIRES (4 * 8192)                                 /* version >= 1 (geo255) : 4 plans haute résolution */

/* Nombre d'octets de RAM d'un .M65, ou 0 si la taille ne correspond à aucune convention :
 * MAME (microtan_m.cpp) lit le champ comme l'adresse de fin, incluse (n + 1 octets) ; geo255 (system.c) et le
 * seul .M65 long connu (blibble.m65, 45 213 octets pour n = $B000) comme un nombre d'octets (n). Le ReadMe de
 * l'émulateur d'origine (« RAM (0000 to RAM Size) ») ne tranche pas. */
static size_t m65_ram_bytes(const uint8_t *data, size_t size)
{
    if (size < 4) return 0;
    size_t n = (size_t)data[2] | ((size_t)data[3] << 8);
    size_t hires = ((size_t)data[0] | ((size_t)data[1] << 8)) >= 1 ? M65_HIRES : 0;
    if (size == 4 + n + 1 + M65_TAIL + hires) return n + 1;
    if (size == 4 + n + M65_TAIL + hires) return n;
    return 0;
}

size_t mt_m65_expected_size(const uint8_t *data, size_t size)
{
    size_t bytes = m65_ram_bytes(data, size);
    return bytes ? size : 0;
}

/* RAM demandée par un .M65 (octets depuis $0000), 0 si le format est inconnu. */
size_t mt_m65_ram_bytes(const uint8_t *data, size_t size)
{
    return m65_ram_bytes(data, size);
}

static void chunky_bits(mt_machine *m, const uint8_t *bits)
{
    for (int i = 0; i < MT_VRAM_SIZE; i++)
        m->chunky_cell[i] = (bits[i / 8] >> (i & 7)) & 1;
}

static void cpu_regs(const uint8_t *b, mt_cpu_regs *r)
{
    r->pc = (uint16_t)(b[0] | (b[1] << 8));
    r->p = b[2];
    r->a = b[3];
    r->x = b[4];
    r->y = b[5];
    r->s = b[6];
}

/* Lecture par blocs (fichier sur la clé, réseau) : tampon de 256 octets. */
typedef struct {
    mt_snap_read_fn read;
    void           *ctx;
    uint32_t        size, first, n;
    uint8_t         buf[256];
    bool            failed;
} reader;

static uint8_t get(reader *r, uint32_t off)
{
    if (off < r->first || off >= r->first + r->n) {
        uint32_t n = r->size - off < sizeof r->buf ? r->size - off : (uint32_t)sizeof r->buf;
        if (off >= r->size || !r->read(r->ctx, off, r->buf, n)) { r->failed = true; return 0; }
        r->first = off;
        r->n = n;
    }
    return r->buf[off - r->first];
}

static void get_block(reader *r, uint32_t off, uint8_t *out, int n)
{
    for (int i = 0; i < n; i++) out[i] = get(r, off + (uint32_t)i);
}

int mt_snapshot_load_stream(mt_machine *m, mt_snap_read_fn read, void *ctx, uint32_t size, mt_cpu_regs *regs)
{
    reader r = { read, ctx, size, 0, 0, { 0 }, false };
    uint8_t b[64];
    if (size == MT_DMP_SIZE) {                                 /* .DMP */
        for (uint32_t i = 0; i < 0x2000; i++)
            mt_write(m, (uint16_t)i, get(&r, i));
        get_block(&r, 0x2000, b, 64);
        chunky_bits(m, b);
        get_block(&r, 0x2000 + 64, b, 7);
        cpu_regs(b, regs);
        return r.failed ? -1 : 0;
    }
    uint8_t head[4];
    if (size < 4) return -1;
    get_block(&r, 0, head, 4);
    size_t bytes = m65_ram_bytes(head, size);                  /* .M65 */
    if (r.failed || !bytes)
        return -1;
    uint32_t base = 4;
    for (uint32_t i = 0; i < bytes; i++)
        mt_write(m, (uint16_t)i, get(&r, base + i));
    base += (uint32_t)bytes;
    for (int i = 0; i < 16; i++) mt_write(m, (uint16_t)(0xBFC0 + i), get(&r, base++));
    for (int i = 0; i < 16; i++) mt_write(m, (uint16_t)(0xBFE0 + i), get(&r, base++));
    for (int i = 0; i < 16; i++) {                             /* $BFF0-$BFF3 seulement */
        uint8_t v = get(&r, base++);
        if (i < 4) mt_write(m, (uint16_t)(0xBFF0 + i), v);
    }
    base++;                                                    /* $BC04 (son Space Invasion) : non émulé */
    m->chunky = get(&r, base++) != 0;
    for (int chip = 0; chip < 2; chip++)                       /* registres des deux AY8910, par le bus */
        for (int i = 0; i < 16; i++) {
            mt_write(m, (uint16_t)(0xBC00 + 2 * chip), (uint8_t)i);
            mt_write(m, (uint16_t)(0xBC01 + 2 * chip), get(&r, base++));
        }
    get_block(&r, base, b, 64);
    chunky_bits(m, b);
    base += 64;
    get_block(&r, base, b, 7);
    cpu_regs(b, regs);
    return r.failed ? -1 : 0;
}

static bool mem_read(void *ctx, uint32_t off, uint8_t *buf, uint32_t len)
{
    const uint8_t *data = ctx;
    for (uint32_t i = 0; i < len; i++) buf[i] = data[off + i];
    return true;
}

int mt_snapshot_load(mt_machine *m, const uint8_t *data, size_t size, mt_cpu_regs *regs)
{
    return mt_snapshot_load_stream(m, mem_read, (void *)data, (uint32_t)size, regs);
}

void mt_snapshot_arm_boot(mt_machine *m, const mt_cpu_regs *r, uint8_t *code)
{
    const uint8_t stub[MT_BOOT_LEN] = {
        0xA2, r->s,                     /* LDX #S */
        0x9A,                           /* TXS    */
        0xA9, (uint8_t)(r->p | 0x30),   /* LDA #P */
        0x48,                           /* PHA    */
        0xA9, r->a,                     /* LDA #A */
        0xA2, r->x,                     /* LDX #X */
        0xA0, r->y,                     /* LDY #Y */
        0x28,                           /* PLP    */
        0x4C, (uint8_t)r->pc, (uint8_t)(r->pc >> 8),   /* JMP PC */
        0xEA,
    };
    for (int i = 0; i < MT_BOOT_LEN; i++) code[i] = stub[i];
    m->boot_code = code;
    m->boot_base = MT_BOOT_BASE;
    m->boot_len = MT_BOOT_LEN;
    m->boot_vector = MT_BOOT_BASE;
    m->boot_exit = r->pc;
    m->boot_jump = MT_BOOT_BASE + MT_BOOT_LEN - 2;     /* octet fort de JMP PC (suivi d'un NOP) */
    m->boot_restore_addr = (uint16_t)(0x100 + r->s);
    m->boot_restore_val = m->mem[0x100 + r->s];
}
