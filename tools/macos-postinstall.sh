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

# 3. Wi-Fi: Arxusion's official AirportMtkWlan 2.4.7, Sequoia Wi-Fi-only build, not nmx-intel's 1.5.0 build
# (1.5.0 forced a firmware reload on wake and the Wi-Fi stayed down; 2.4.7 came back alone in 2 of 2 sleeps).
# Needs -mtknobtsubsysreset -mtkbtportresetoff in the boot-args (tools/make_config.py, installed stage).
# The kext goes where nmx-intel's install.sh looks for it, so its AuxKC rebuild and checks are reused.
WIFI_VER=2.4.7
WIFI_ZIP=AirportMtkWlan-Sequoia-WiFi-v$WIFI_VER.zip
WIFI_SHA=1e1db1d60b64ffafa299ec0808eda4a0066258119fedff1eb30c8ac08df7c086   # digest published on GitHub
WIFI_OUT=$HOME/nmx-build/wifi5/out
installed_wifi=$(defaults read /Library/Extensions/AirportMtkWlan.kext/Contents/Info CFBundleShortVersionString 2>/dev/null || true)
if [ "$installed_wifi" = "$WIFI_VER" ]; then
  step "Wi-Fi $WIFI_VER já instalado"
else
  step "baixando o Wi-Fi (AirportMtkWlan $WIFI_VER)${installed_wifi:+, no lugar da $installed_wifi}"
  T=$(mktemp -d)
  curl -sfL -o "$T/$WIFI_ZIP" "https://github.com/Arxusion/AirportMtkWlan/releases/download/v$WIFI_VER/$WIFI_ZIP" \
    || die "não consegui baixar $WIFI_ZIP"
  [ "$(shasum -a 256 "$T/$WIFI_ZIP" | cut -d' ' -f1)" = "$WIFI_SHA" ] || die "SHA-256 de $WIFI_ZIP não confere"
  ditto -x -k "$T/$WIFI_ZIP" "$T/x"
  [ -f "$T/x/AirportMtkWlan.kext/Contents/MacOS/AirportMtkWlan" ] || die "$WIFI_ZIP sem AirportMtkWlan.kext"
  mkdir -p "$WIFI_OUT" && rm -rf "$WIFI_OUT/AirportMtkWlan.kext" && ditto "$T/x/AirportMtkWlan.kext" "$WIFI_OUT/AirportMtkWlan.kext"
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
