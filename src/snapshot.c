/* SPDX-License-Identifier: EUPL-1.2 */
#include "snapshot.h"

size_t mt_m65_expected_size(const uint8_t *data, size_t size)
{
    if (size < 4) return 0;
    size_t ramend = (size_t)data[2] | ((size_t)data[3] << 8);
    return 2 + 2 + ramend + 1 + 16 + 16 + 16 + 1 + 1 + 16 + 16 + 64 + 7;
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

int mt_snapshot_load(mt_machine *m, const uint8_t *data, size_t size, mt_cpu_regs *regs)
{
    if (size == MT_DMP_SIZE) {                                 /* .DMP */
        for (int i = 0; i < 0x2000; i++)
            mt_write(m, (uint16_t)i, data[i]);
        chunky_bits(m, data + 0x2000);
        cpu_regs(data + 0x2000 + 64, regs);
        return 0;
    }
    if (size < 4 || mt_m65_expected_size(data, size) != size)
        return -1;
    size_t ramend = (size_t)data[2] | ((size_t)data[3] << 8);  /* .M65 */
    size_t base = 4;
    for (size_t i = 0; i <= ramend; i++)
        mt_write(m, (uint16_t)i, data[base + i]);
    base += ramend + 1;
    for (int i = 0; i < 16; i++) mt_write(m, (uint16_t)(0xBFC0 + i), data[base++]);
    for (int i = 0; i < 16; i++) mt_write(m, (uint16_t)(0xBFE0 + i), data[base++]);
    for (int i = 0; i < 16; i++) {                             /* $BFF0-$BFF3 seulement */
        if (i < 4) mt_write(m, (uint16_t)(0xBFF0 + i), data[base]);
        base++;
    }
    base++;                                                    /* $BC04 (son Space Invasion) : non émulé */
    m->chunky = data[base++] != 0;
    for (int chip = 0; chip < 2; chip++)                       /* registres des deux AY8910, par le bus */
        for (int i = 0; i < 16; i++) {
            mt_write(m, (uint16_t)(0xBC00 + 2 * chip), (uint8_t)i);
            mt_write(m, (uint16_t)(0xBC01 + 2 * chip), data[base++]);
        }
    chunky_bits(m, data + base);
    base += 64;
    cpu_regs(data + base, regs);
    return 0;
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
    m->boot_restore_addr = (uint16_t)(0x100 + r->s);
    m->boot_restore_val = m->mem[0x100 + r->s];
}
