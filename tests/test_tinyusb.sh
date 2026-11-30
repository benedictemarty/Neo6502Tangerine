#!/usr/bin/env bash
# SPDX-License-Identifier: EUPL-1.2
# Le firmware doit contenir le correctif TinyUSB Data Seq et la reprise de la clé USB (msc_app.c du socle).
cd "$(dirname "$0")/.." || exit 1
pass=0; fail=0
ok() { echo "PASS  $1"; pass=$((pass + 1)); }
ko() { echo "FAIL  $1"; fail=$((fail + 1)); }

for elf in build/pico/microtan.elf build/pico-vdu/microtan.elf; do
    d=$(basename "$(dirname "$elf")")
    if [ ! -f "$elf" ] || ! command -v arm-none-eabi-nm >/dev/null; then echo "SKIP  TinyUSB ($elf ou arm-none-eabi-nm absent)"; continue; fi
    sym=$(arm-none-eabi-nm "$elf")
    if grep -q ' hcd_rp2040_data_seq_errors$' <<<"$sym"; then ok "$d : hôte USB corrigé (compteur d'erreurs de séquence)"
    else ko "$d : TinyUSB sans le correctif Data Seq"; fi
    if grep -q ' msc_recoveries$' <<<"$sym" && grep -q ' tuh_msc_abort$' <<<"$sym"; then ok "$d : reprise Bulk-Only de la clé liée"
    else ko "$d : reprise Bulk-Only absente"; fi
    if grep -aqF 'Data Seq Error' "$elf"; then ko "$d : panic « Data Seq Error » encore présent"
    else ok "$d : plus de panic « Data Seq Error »"; fi
done

echo "---- TinyUSB : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
