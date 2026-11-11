#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Le cœur 1 (vidéo) ne doit atteindre ni fonction ni table en flash : sinon, quand le cœur 0 sollicite la
# flash (USB, jeux), la ligne arrive en retard (trait rouge). Outil commun : Neo6502Socle/tools/core1_flash.py.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ELF="${ELF:-$ROOT/build/pico/microtan.elf}"
TOOL="${CORE1_FLASH:-$HOME/Projets/Neo6502Socle/tools/core1_flash.py}"
[ -f "$ELF" ] || { echo "SKIP  cœur 1 sans flash ($ELF absent)"; exit 0; }
[ -f "$TOOL" ] || { echo "SKIP  cœur 1 sans flash ($TOOL absent)"; exit 0; }
out=$(python3 "$TOOL" "$ELF" --racine core1_main --racine dvi_dma0_irq --court)
if [[ "$out" == "0 fonction(s) en flash, 0 littéral(aux) en flash"* ]]; then
    echo "PASS  cœur 1 : rien en flash, $(basename "$(dirname "$ELF")") ($out)"
else
    echo "FAIL  cœur 1 : $out"
    python3 "$TOOL" "$ELF" --racine core1_main --racine dvi_dma0_irq
    exit 1
fi
