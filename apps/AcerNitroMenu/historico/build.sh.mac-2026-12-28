#!/bin/bash
# Compila no Mac (Xcode Command Line Tools). ./build.sh --test só roda o teste da curva.
set -euo pipefail
cd "$(dirname "$0")"
if [ "${1:-}" = "--test" ]; then
  swiftc -parse-as-library -D SELFTEST -target x86_64-apple-macos13.0 AcerNitroMenu.swift -o /tmp/acernitromenu-test
  /tmp/acernitromenu-test; rm -f /tmp/acernitromenu-test; exit
fi
APP=AcerNitroMenu.app
rm -rf "$APP"
mkdir -p "$APP/Contents/MacOS"
swiftc -O -parse-as-library -target x86_64-apple-macos13.0 AcerNitroMenu.swift -o "$APP/Contents/MacOS/AcerNitroMenu"
install -m 644 Info.plist "$APP/Contents/Info.plist"  # readable after install.sh copies it as root
codesign -s - --force "$APP"
echo "Pronto: $PWD/$APP"
