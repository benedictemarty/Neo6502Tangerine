#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Cohérence des numéros : VERSION, dernière étiquette git, état du README, étiquette du socle.
cd "$(dirname "$0")/.." || exit 1
pass=0; fail=0
ok() { echo "PASS  $1"; pass=$((pass + 1)); }
ko() { echo "FAIL  $1"; fail=$((fail + 1)); }

v=$(cat VERSION)
if [[ $v =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then ok "VERSION au format X.Y.Z ($v)"; else ko "VERSION mal formé : « $v »"; fi

last=$(git tag -l 'v[0-9]*' 2>/dev/null | sed 's/^v//' | sort -V | tail -1)
if [ -z "$last" ]; then echo "SKIP  aucune étiquette git"
elif [ "$(printf '%s\n%s\n' "$last" "$v" | sort -V | tail -1)" = "$v" ]; then ok "VERSION >= dernière étiquette (v$last)"
else ko "VERSION ($v) en retard sur l'étiquette v$last"; fi

if grep -qF "**État (v$v)**" README.md; then ok "README : état de la v$v"; else ko "README : « **État (v$v)** » absent"; fi

mk=$(sed -n 's/^SOCLE_TAG ?= //p' Makefile)
sh=$(sed -n 's/^SOCLE_TAG="${SOCLE_TAG:-\(.*\)}"$/\1/p' scripts/fetch_socle.sh)
if [ -n "$mk" ] && [ "$mk" = "$sh" ]; then ok "socle : même étiquette dans Makefile et fetch_socle.sh ($mk)"
else ko "socle : Makefile « $mk », fetch_socle.sh « $sh »"; fi

echo "---- version : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
