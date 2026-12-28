#!/bin/bash
# Read-only: asks ACPI (acpi_call) for the firmware variables that gate GUAM/SPL1, the path that cuts PL1.
# GUAM runs only when S0ID == 1 and OSYS < 0x07DF; SPL1/RPL1 only when PLCS != 0.
# These names are fields (DSDT.dsl:1173), not methods: evaluating them only reads.
set -euo pipefail
[ -w /proc/acpi/call ] || { echo "Rode como root, com o módulo acpi_call carregado."; exit 1; }
for v in OSYS DPTF S0ID PSCP PLCS PLVL; do
  echo "\\$v" > /proc/acpi/call
  printf '%s = %s\n' "$v" "$(tr -d '\0' < /proc/acpi/call)"
done
