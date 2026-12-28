#!/bin/bash
# Instala no Mac. Uso: ./install.sh [--login]  (--login inicia o app no login)
set -euo pipefail
cd "$(dirname "$0")"
[ -d AcerNitroMenu.app ] || { echo "Rode ./build.sh primeiro."; exit 1; }
U="${SUDO_USER:-$(id -un)}"
H=$(eval echo "~$U")
LOGIN=0; [ "${1:-}" = "--login" ] && LOGIN=1
if [ "$LOGIN" = 0 ]; then
  read -r -p "Iniciar o app no login? [s/N] " r
  [[ "$r" =~ ^[sS]$ ]] && LOGIN=1
fi

TMP=$(mktemp)
trap 'rm -f "$TMP"' EXIT
{
  # Exact values only: in sudoers a `*` also matches spaces, so `mode=*` would let any program
  # append other sysctls (kern.x=y) and write them as root. Same sets the app and the kext accept.
  rule() { for v in "${@:2}"; do echo "$U ALL=(root) NOPASSWD: /usr/sbin/sysctl -w kern.acernitro.$1=$v"; done; }
  rule mode 0 1 4
  rule fan 0 1 2
  rule fan_cpu 0 $(seq 30 100)
  rule fan_gpu 0 $(seq 30 100)
  rule battlimit 0 1
  rule usbcharge 0 10 20 30
  rule kbtimeout 0 1
  rule fan_timeout 15 120
  rule autoperf 0 1
  rule hwpboost 0 1
  rule pscale 0 1
} > "$TMP"
/usr/sbin/visudo -cf "$TMP"

sudo rm -rf /Applications/AcerNitroMenu.app
sudo cp -R AcerNitroMenu.app /Applications/
sudo install -m 0440 -o root -g wheel "$TMP" /etc/sudoers.d/acernitro
echo "App e regra do sudo instalados."

if [ "$LOGIN" = 1 ]; then
  P="$H/Library/LaunchAgents/local.acernitro.menu.plist"
  mkdir -p "$H/Library/LaunchAgents"
  cat > "$P" <<PL
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
	<key>Label</key><string>local.acernitro.menu</string>
	<key>ProgramArguments</key><array><string>/Applications/AcerNitroMenu.app/Contents/MacOS/AcerNitroMenu</string></array>
	<key>RunAtLoad</key><true/>
</dict>
</plist>
PL
  echo "Início no login ativado."
fi
echo "Abra com: open /Applications/AcerNitroMenu.app"
