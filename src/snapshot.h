/* SPDX-License-Identifier: EUPL-1.2 */
/*
 * Instantanés Microtan : .DMP (Fabrice Frances, 8 263 octets) et .M65 (Geoff MacDonald), comme MAME
 * (microtan_m.cpp, snapshot_copy) : les octets sont écrits par le bus (mt_write), y compris les registres
 * des VIA et de $BFF0-$BFF3 ; les registres AY8910 et $BC04 sont ignorés tant que le son n'est pas émulé.
 */
#ifndef SNAPSHOT_H
#define SNAPSHOT_H

#include <stddef.h>
#include <stdint.h>

#include "microtan.h"

typedef struct {
    uint16_t pc;
    uint8_t  p, a, x, y, s;         /* s : octet bas du pointeur de pile ($01xx) */
} mt_cpu_regs;

#define MT_DMP_SIZE 8263

/* Taille attendue d'un .M65 d'après son en-tête ; 0 si trop court. */
size_t mt_m65_expected_size(const uint8_t *data, size_t size);

/* Charge l'instantané dans la machine ; 0 si correct, -1 si le format est inconnu. */
int mt_snapshot_load(mt_machine *m, const uint8_t *data, size_t size, mt_cpu_regs *regs);

#endif
