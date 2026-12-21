#!/bin/bash
# Post-install for macOS Sequoia on the ANV15-51: Wi-Fi (AirportMtkWlan) and the accelerated desktop
# (nullmoth's NVIDIA driver), following kitsuneislife/nmx-intel's README.
# Run it in macOS as your user (it asks for sudo when needed), booted with the "installed" EFI
# (SIP 0x0A43). Run it again after each reboot it asks for: every step is skipped once done.
#   bash /Volumes/OPENCORE/macos-postinstall.sh
set -euo pipefail

NMX_REV=368ff53          # nmx-intel commit these steps were read from (2026-12-08)
NMX=$HOME/nmx-intel
NM=$HOME/nmx-build/nvidia-macos-driver
step() { printf '\n==> %s\n' "$*"; }
die() { printf '\nERRO: %s\n' "$*" >&2; exit 1; }

# 1. Checks.
[ "$(uname)" = Darwin ] || die "rode isto no macOS"
[ "$(sw_vers -productVersion | cut -d. -f1)" = 15 ] || die "feito para o Sequoia (15.x), este é $(sw_vers -productVersion)"
! csrutil status | grep -q 'status: enabled\.' \
  || die "SIP está ligado: dê boot com a EFI completa (stage installed, csr-active-config 0x0A43)"
curl -sfI https://github.com >/dev/null || die "sem internet: ligue o cabo de rede ou o iPhone no USB"
if ! xcode-select -p >/dev/null 2>&1; then
  xcode-select --install || true
  die "instale as Command Line Tools na janela que abriu e rode o script de novo"
fi

# 2. Sources.
step "baixando nmx-intel e o driver do nullmoth"
[ -d "$NMX/.git" ] || git clone -q https://github.com/kitsuneislife/nmx-intel "$NMX"
git -C "$NMX" fetch -q --depth 50 origin main 2>/dev/null || true
git -C "$NMX" checkout -q "$NMX_REV" || die "commit $NMX_REV do nmx-intel não encontrado"
mkdir -p "$(dirname "$NM")"
[ -d "$NM/.git" ] || git clone -q https://github.com/nullmoth/nvidia-macos-driver "$NM"
git -C "$NM" fetch -q --tags || true

# 3. Wi-Fi.
if [ -d /Library/Extensions/AirportMtkWlan.kext ]; then
  step "Wi-Fi já instalado"
else
  step "compilando o Wi-Fi (AirportMtkWlan)"
  bash "$NMX/tools/wifi/build-airport.sh"
  step "instalando o Wi-Fi"
  sudo bash "$NMX/tools/wifi/install.sh" airport
  printf '\nWi-Fi instalado. Reinicie e rode o script de novo.\n'
  exit 0
fi

# 4. NVIDIA driver: installed through nullmoth's 1401 app (GUI), not scriptable here.
if ! kmutil showloaded 2>/dev/null | grep -q com.nullmoth.NVRM; then
  step "falta o driver da NVIDIA"
  cat <<'EOF'
Instale o driver do nullmoth pelo app 1401 (instruções no README que vai abrir).
- Deixe DESLIGADO o driver de teste "AMD / Intel".
- Reinicie e confira em Informações do Sistema > Gráficos que a RTX 3050 aparece com Metal.
- Depois rode este script de novo.
Se a tela ficar preta: no OpenCore aperte Espaço > "Start once without NVIDIA driver".
EOF
  open https://github.com/nullmoth/nvidia-macos-driver || true
  exit 0
fi
step "driver da NVIDIA carregado"

# 5. NMIntelFB (README's RTX-only bridge) is not installed: nmx-intel's pitfalls.md says it hangs or goes black on
# nullmoth 2.9+, and 1401 installs 3.x (black screen on this laptop, 2026-12-21). Upstream moved to WhateverXe.
step "Wi-Fi e driver da NVIDIA instalados; o NMIntelFB fica de fora (tela preta no nullmoth 2.9+)"
