#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# TinyUSB 0.21.0 propre au projet : copie dans build/tinyusb, puis correctif Data Seq du socle
# (patches/tinyusb-data-seq.sh : erreur de séquence de l'hôte USB sans panic, reprise de la clé).
# La copie d'origine, partagée entre projets, n'est pas modifiée. TINYUSB_SRC choisit une autre source.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
OUT="$ROOT/build/tinyusb"
PATCH="$ROOT/build/socle/platforms/rp2040/patches/tinyusb-data-seq.sh"
SRC="${TINYUSB_SRC:-}"
if [ -z "$SRC" ]; then
    for d in "$HOME/neo-deps/tinyusb-0.21" "$HOME/Projets/Neo6502Socle/platforms/rp2040/lib/tinyusb"; do
        if [ -f "$d/src/tusb.h" ]; then SRC="$d"; break; fi
    done
fi
rm -rf "$OUT" "$OUT.tmp"
if [ -z "$SRC" ] || [ ! -f "$SRC/src/tusb.h" ]; then
    echo "SKIP  TinyUSB : source absente (TINYUSB_SRC=…)"
    exit 0
fi
v=$(awk '/^#define TUSB_VERSION_(MAJOR|MINOR|REVISION) /{v = v sep $3; sep = "."} END {print v}' "$SRC/src/tusb_option.h")
[ "$v" = 0.21.0 ] || { echo "fetch_tinyusb : version « $v » dans $SRC, 0.21.0 attendue" >&2; exit 1; }
[ -f "$PATCH" ] || { echo "fetch_tinyusb : correctif absent ($PATCH) : make socle" >&2; exit 1; }
mkdir -p "$ROOT/build"
cp -a "$SRC" "$OUT.tmp"
rm -rf "$OUT.tmp/.git"
sh "$PATCH" "$OUT.tmp"
echo "TinyUSB $v copiée de $SRC" > "$OUT.tmp/NEO_PATCH"
mv "$OUT.tmp" "$OUT"
cat "$OUT/NEO_PATCH"
