#!/usr/bin/env bash
# Récupère les émulateurs de référence (non versionnés) dans references/.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REF="$ROOT/references"
mkdir -p "$REF"

if [ ! -d "$REF/microtan65/.git" ]; then
    git clone https://github.com/geo255/microtan65.git "$REF/microtan65"
else
    git -C "$REF/microtan65" pull --ff-only
fi

# MAME : clone partiel limité au driver Tangerine.
if [ ! -d "$REF/mame/.git" ]; then
    git clone --depth 1 --filter=blob:none --sparse https://github.com/mamedev/mame.git "$REF/mame"
    git -C "$REF/mame" sparse-checkout set src/mame/tangerine
else
    git -C "$REF/mame" pull --ff-only
fi
