#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Fabrique une ROM SAA5050 au format attendu par MAME (96 caractères x 10 lignes, 5 bits, bit 4 à gauche) à
partir de la police Bedstead du socle (bbc_teletext_font.h, CC0). Pour les comparaisons de mémoire avec MAME
seulement : ce n'est pas la ROM d'origine (empreinte différente, simple avertissement de MAME).
  saa5050_rom.py bbc_teletext_font.h sortie"""
import re
import sys

src = open(sys.argv[1]).read()
rows = re.findall(r"\{((?:0x[0-9A-Fa-f]{2},\s*){8}0x[0-9A-Fa-f]{2})\}", src)
assert len(rows) == 96, len(rows)
out = bytearray()
for r in rows:
    vals = [int(x, 16) for x in r.split(",")]
    out += bytes(vals) + b"\x00"                     # 9 lignes + 1 vide = 10
open(sys.argv[2], "wb").write(out)
