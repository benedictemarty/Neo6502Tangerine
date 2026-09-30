#!/usr/bin/env bash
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
