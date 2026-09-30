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

# Compatibilité pico-sdk 1.x et 2.x : dma_debug_channel_hw_t.tcr est devenu dbg_tcr dans le SDK 2.0.
# Le champ est choisi à la compilation selon PICO_SDK_VERSION_MAJOR (idempotent, réutilisable ailleurs).
F="$DIR/software/libdvi/dvi.c"
if ! grep -q "DVI_DMA_DBG_TCR" "$F"; then
    git -C "$DIR" checkout -q -- software/libdvi/dvi.c
    sed -i 's/\]\.tcr != /].DVI_DMA_DBG_TCR != /' "$F"
    sed -i '0,/^#include "dvi.h"/s//#include "dvi.h"\n\n\/\/ pico-sdk 2.x : dma_debug_channel_hw_t.tcr renommé dbg_tcr\n#if PICO_SDK_VERSION_MAJOR >= 2\n#define DVI_DMA_DBG_TCR dbg_tcr\n#else\n#define DVI_DMA_DBG_TCR tcr\n#endif/' "$F"
fi
grep -q "DVI_DMA_DBG_TCR != " "$F" && grep -q "#define DVI_DMA_DBG_TCR dbg_tcr" "$F" \
    && echo "PicoDVI : correctif tcr/dbg_tcr (pico-sdk 1.x et 2.x) appliqué"
