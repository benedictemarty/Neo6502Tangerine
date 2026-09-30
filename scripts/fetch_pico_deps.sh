#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Récupère PicoDVI (fork vsladkov, BSD-3, avec la configuration olimex_neo6502_cfg) dans pico/lib.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DIR="$ROOT/pico/lib/PicoDVI"
COMMIT=7e15fb8
if [ ! -d "$DIR/.git" ]; then
    git clone https://github.com/vsladkov/PicoDVI.git "$DIR"
fi
git -C "$DIR" fetch -q origin
git -C "$DIR" checkout -q "$COMMIT"
echo "PicoDVI $(git -C "$DIR" log --oneline -1)"

# Compatibilité pico-sdk >= 2.0 : dma_debug_channel_hw_t.tcr est devenu dbg_tcr.
sed -i 's/\]\.tcr != /].dbg_tcr != /' "$DIR/software/libdvi/dvi.c"
grep -q 'dbg_tcr' "$DIR/software/libdvi/dvi.c" && echo "PicoDVI : correctif dbg_tcr (pico-sdk 2.x) appliqué"
