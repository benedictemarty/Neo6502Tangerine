#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Vérifie l'intégrité des ROMs et leur conformité aux empreintes attendues par MAME.
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
ROMS="$ROOT/roms"
MAME_SRC="$ROOT/references/mame/src/mame/tangerine/microtan.cpp"
fail=0; pass=0

check() { # description, commande...
    local desc="$1"; shift
    if "$@" >/dev/null 2>&1; then echo "PASS  $desc"; pass=$((pass+1))
    else echo "FAIL  $desc"; fail=$((fail+1)); fi
}

check "SHA1SUMS des ROMs" bash -c "cd '$ROMS' && sha1sum -c SHA1SUMS"
check "tanbug3b.k3 fait 2048 octets" test "$(stat -c%s "$ROMS/mt65/tanbug3b.k3")" -eq 2048
check "microtan.rom fait 16384 octets" test "$(stat -c%s "$ROMS/microtan.rom")" -eq 16384
check "tanbug_orig.k3 = fin de microtan_original.rom" cmp -s "$ROMS/mt65/tanbug_orig.k3" <(tail -c 2048 "$ROMS/microtan_original.rom")
check "tanbug3b.k3 = fin de microtan.rom" cmp -s "$ROMS/mt65/tanbug3b.k3" <(tail -c 2048 "$ROMS/microtan.rom")

if [ -f "$MAME_SRC" ]; then
    for f in tanbug3b.k3 charset.rom; do
        sha=$(sha1sum "$ROMS/mt65/$f" | cut -d' ' -f1)
        check "$f référencé par MAME (SHA1 $sha)" grep -q "\"$f\".*SHA1($sha)" "$MAME_SRC"
    done
    # tanbug_orig.k3 = TANBUG V2.3 « patched » de MAME (BIOS tanbug23p) : deux ROM de 1 Ko
    sha=$(head -c 1024 "$ROMS/mt65/tanbug_orig.k3" | sha1sum | cut -d' ' -f1)
    check "tanbug_orig.k3 \$F800 = tanbug_2.rom de MAME (TANBUG V2.3 patched)" grep -q "\"tanbug_2.rom\".*SHA1($sha)" "$MAME_SRC"
    sha=$(tail -c 1024 "$ROMS/mt65/tanbug_orig.k3" | sha1sum | cut -d' ' -f1)
    check "tanbug_orig.k3 \$FC00 = tanbug.rom de MAME (TANBUG V2.3 patched)" grep -q "\"tanbug.rom\".*SHA1($sha)" "$MAME_SRC"
else
    echo "SKIP  comparaison MAME (references/mame absent)"
fi

echo "---- $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
