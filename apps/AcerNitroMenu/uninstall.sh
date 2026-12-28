#!/bin/bash
# Remove app, regra do sudo e LaunchAgent.
set -euo pipefail
U="${SUDO_USER:-$(id -un)}"
H=$(eval echo "~$U")
pkill -x AcerNitroMenu || true
launchctl unload "$H/Library/LaunchAgents/local.acernitro.menu.plist" 2>/dev/null || true
rm -f "$H/Library/LaunchAgents/local.acernitro.menu.plist"
sudo rm -rf /Applications/AcerNitroMenu.app
sudo rm -f /etc/sudoers.d/acernitro
echo "Removido."
