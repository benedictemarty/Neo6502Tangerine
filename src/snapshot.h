/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Instantanés Microtan : .DMP (Fabrice Frances, 8 263 octets) et .M65 (Geoff MacDonald), comme MAME
 * (microtan_m.cpp, snapshot_copy) : les octets sont écrits par le bus (mt_write), y compris les registres
 * des VIA, de $BFF0-$BFF3 et des deux AY8910 (carte son, si présente) ; $BC04 (son Space Invasion,
 * matériel non documenté) est ignoré.
 */
#ifndef SNAPSHOT_H
#define SNAPSHOT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "microtan.h"

typedef struct {
    uint16_t pc;
    uint8_t  p, a, x, y, s;         /* s : octet bas du pointeur de pile ($01xx) */
} mt_cpu_regs;

#define MT_DMP_SIZE 8263

/* `size` si c'est un .M65 valide (adresse de fin incluse comme MAME, ou nombre d'octets comme geo255 ;
 * version >= 1 : 4 plans haute résolution de 8 Ko à la fin, ignorés), 0 sinon. */
size_t mt_m65_expected_size(const uint8_t *data, size_t size);
/* RAM demandée par un .M65 (octets depuis $0000), 0 si le format est inconnu. */
size_t mt_m65_ram_bytes(const uint8_t *data, size_t size);

/* Charge l'instantané dans la machine ; 0 si correct, -1 si le format est inconnu. */
int mt_snapshot_load(mt_machine *m, const uint8_t *data, size_t size, mt_cpu_regs *regs);
/* Même chose, lu par blocs (rappel à position, signature de neo_file_read_cb) : fichier de la clé ou du réseau. */
typedef bool (*mt_snap_read_fn)(void *ctx, uint32_t offset, uint8_t *buf, uint32_t len);
int mt_snapshot_load_stream(mt_machine *m, mt_snap_read_fn read, void *ctx, uint32_t size, mt_cpu_regs *regs);

/*
 * Démarrage d'un instantané sur un vrai 6502, dont on ne peut pas écrire les registres : après
 * mt_snapshot_load, arme une amorce servie par la machine. Au reset suivant, le vecteur $FFFC pointe sur
 * l'amorce (MT_BOOT_BASE, zone d'E/S libre) : LDX #S / TXS / LDA #P / PHA / LDA #A / LDX #X / LDY #Y /
 * PLP / JMP PC. PHA écrit un octet en $0100+S : il est remis à sa valeur quand le 6502 lit PC après avoir lu le
 * JMP (les lectures antérieures de PC, comme celles d'un W65C02 au reset, sont ignorées).
 * Le tampon code (MT_BOOT_LEN octets) doit rester valide jusque-là.
 */
#define MT_BOOT_BASE 0xBF00
#define MT_BOOT_LEN  17
void mt_snapshot_arm_boot(mt_machine *m, const mt_cpu_regs *regs, uint8_t *code);

#endif
