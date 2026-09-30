#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Copie les ROMs de references/microtan65/assets vers roms/ et extrait le jeu MAME mt65.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ASSETS="$ROOT/references/microtan65/assets"
ROMS="$ROOT/roms"
[ -d "$ASSETS" ] || { echo "Lancer d'abord scripts/fetch_references.sh" >&2; exit 1; }

mkdir -p "$ROMS/mt65"
cp "$ASSETS/microtan.rom" "$ASSETS/tandos.rom" "$ASSETS/charset.rom" "$ASSETS/saa5050.chr" "$ROMS/"
cp "$ASSETS/rom_archive/microtan_original.rom" "$ROMS/"
# Les 2 derniers Ko de microtan.rom ($F800-$FFFF) sont TANBUG V3B.
tail -c 2048 "$ASSETS/microtan.rom" > "$ROMS/mt65/tanbug3b.k3"
cp "$ASSETS/charset.rom" "$ROMS/mt65/"
# Moniteur de microtan_original.rom ($F800-$FFFF) : TANBUG de version non identifiée
# (CRC 75e32d40, inconnu de MAME) ; fonctionne sur la carte seule, contrairement à V3B.
tail -c 2048 "$ASSETS/rom_archive/microtan_original.rom" > "$ROMS/mt65/tanbug_orig.k3"
# ROM de TANEX ($C000-$F7FF, 14 Ko) : BASIC (basl, basm, bash), Toolkit, XBUG, depuis microtan_original.rom.
head -c 14336 "$ASSETS/rom_archive/microtan_original.rom" > "$ROMS/mt65/tanex.rom"
