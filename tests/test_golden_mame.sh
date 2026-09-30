#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Comparaison golden : RAM $0000-$03FF après le démarrage de TANBUG, MAME mt65 contre mt_host.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
HOST="$ROOT/build/mt_host"
TMP="$(mktemp -d)"; trap 'rm -rf "$TMP"' EXIT
fail=0; pass=0

command -v mame >/dev/null || { echo "SKIP  golden MAME (mame absent)"; exit 0; }
[ -x "$HOST" ] || { echo "SKIP  golden MAME (build/mt_host absent)"; exit 0; }

# rom locale : nom de BIOS MAME sous lequel la charger
for pair in tanbug3b.k3:tanbug3b tanbug_orig.k3:tanbug31; do
    rom="${pair%%:*}"; bios="${pair##*:}"
    [ -f "$ROOT/roms/mt65/$rom" ] || { echo "SKIP  $rom absente"; continue; }
    mkdir -p "$TMP/$bios/mt65"
    cp "$ROOT/roms/mt65/$rom" "$TMP/$bios/mt65/$bios.k3"
    cp "$ROOT/roms/mt65/charset.rom" "$TMP/$bios/mt65/"
    MT_DUMP="$TMP/$bios.mame" mame mt65 -bios "$bios" -rompath "$TMP/$bios" \
        -keyboard "" -tanbus:tanex "" -tanbus:0 "" -tanbus:2 "" \
        -video none -sound none -nothrottle -skip_gameinfo -seconds_to_run 5 \
        -autoboot_script "$ROOT/tests/mame/dump_ram.lua" >/dev/null 2>&1
    "$HOST" --rom "$ROOT/roms/mt65/$rom" --cycles 1500000 --dump-ram "$TMP/$bios.host"
    if [ -s "$TMP/$bios.mame" ] && cmp -s "$TMP/$bios.mame" <(head -c 1024 "$TMP/$bios.host"); then
        echo "PASS  $rom : RAM \$0000-\$03FF identique à MAME"; pass=$((pass+1))
    else
        echo "FAIL  $rom : RAM différente de MAME"; fail=$((fail+1))
        [ -s "$TMP/$bios.mame" ] && cmp -l "$TMP/$bios.mame" <(head -c 1024 "$TMP/$bios.host") | head -5
    fi
done
echo "---- golden MAME : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
