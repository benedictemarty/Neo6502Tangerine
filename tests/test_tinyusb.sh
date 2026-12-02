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
    taille=$(arm-none-eabi-nm -S "$elf" | awk '$4 == "hcd_edpt_abort_xfer" {print $2}')
    if [ -n "$taille" ] && [ $((16#$taille)) -gt 16 ]; then ok "$d : abandon de transfert USB écrit (hcd_edpt_abort_xfer)"
    else ko "$d : hcd_edpt_abort_xfer vide (clé muette : panic « buf_ctrl … already available »)"; fi
    if grep -q ' neo_fatfs_last_write_us' <<<"$sym"; then ok "$d : synchronisation de la clé différée"
    else ko "$d : f_sync à chaque écriture (NEO_FATFS_SYNC_DELAY_MS à 0)"; fi
done
if grep -q '^ *MSC_IO_TIMEOUT_US=5000000' "$(dirname "$0")/../pico/CMakeLists.txt"; then ok "délai d'abandon USB porté à 5 s"
else ko "délai d'abandon USB laissé à 1 s (un abandon rend la clé muette)"; fi

echo "---- TinyUSB : $pass réussi(s), $fail échec(s)"
[ "$fail" -eq 0 ]
