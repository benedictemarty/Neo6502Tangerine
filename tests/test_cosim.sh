#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Co-simulation du firmware RP2040 (libemul + 65C02 de Phosphoneo) : même RAM que mt_host
# après le démarrage de TANBUG, et frappe clavier par le vrai chemin du firmware.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ELF="$ROOT/build/pico/microtan.elf"
COSIM="$ROOT/build/mt_cosim"
HOST="$ROOT/build/mt_host"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0
check() { if "${@:2}" >/dev/null 2>&1; then echo "PASS  $1"; pass=$((pass+1)); else echo "FAIL  $1"; fail=$((fail+1)); fi; }

for f in "$ELF" "$COSIM" "$HOST"; do
    [ -e "$f" ] || { echo "SKIP  co-simulation ($f absent)"; exit 0; }
done

"$COSIM" "$ELF" 1500000 --dump-ram "$TMP/cosim.bin" --screen-text "$TMP/boot.txt" 2>"$TMP/boot.log"
# Le firmware est construit avec TANEX (option CMake MT_TANEX, par défaut).
"$HOST" --tanex "$ROOT/roms/mt65/tanex.rom" --cycles 1500000 --dump-ram "$TMP/host.bin"
check "firmware (TANEX) : RAM \$0000-\$1FFF identique à mt_host après 1,5 M cycles" cmp -s "$TMP/cosim.bin" <(head -c 8192 "$TMP/host.bin")
check "firmware : bannière TANBUG" grep -qx "TANBUG *" "$TMP/boot.txt"
check "firmware : message de démarrage sur l'UART (TANEX)" grep -q "Microtan 65 sur Neo6502 : RAM 8192 octets, 750000 Hz, TANEX" "$TMP/boot.log"

"$COSIM" "$ELF" 3000000 --type-at '1500000:MFC00\n' --screen-text "$TMP/m.txt" 2>/dev/null
check "firmware : clavier (file, IRQ GPIO25) -> MFC00,4C," grep -q "^MFC00,4C," "$TMP/m.txt"

echo "---- co-simulation : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
