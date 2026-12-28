#!/usr/bin/env bash
# Build the OpenCore EFI folder for the Acer Nitro V 15 ANV15-51 from pinned upstream releases.
#
#   tools/build.sh [--release] [--stage installer|installed] [--ssd] [--smbios FILE] [--nullmoth EFI_DIR]
#
# Output: build/EFI (BOOT/BOOTx64.efi + OC/). The DEBUG build of OpenCore is the default while the
# EFI is validated; --release switches to RELEASE. --smbios fills the serial numbers from a private
# JSON file (never commit it). --nullmoth copies AMFIPass.kext and NullMothSafe.efi from an EFI the
# 1401 app has set up (PolyForm Noncommercial, so not downloaded here). Downloads are cached in
# $EFI_CACHE (default: .cache/).
#
# Needs: curl, unzip, sha256sum, iasl (acpica), python3.
set -euo pipefail

REPO="$(cd "$(dirname "$0")/.." && pwd)"
CACHE="${EFI_CACHE:-$REPO/.cache}"
OUT="$REPO/build"
FLAVOR=DEBUG
STAGE=installer
SMBIOS=()
NULLMOTH=
SSD=()

while [[ $# -gt 0 ]]; do
  case "$1" in
    --release) FLAVOR=RELEASE ;;
    --stage) STAGE="$2"; shift ;;
    --smbios) SMBIOS=(--smbios "$(realpath "$2")"); shift ;;
    --nullmoth) NULLMOTH="$(realpath "$2")"; shift ;;
    --ssd) SSD=(--ssd) ;;
    *) echo "unknown option: $1" >&2; exit 2 ;;
  esac
  shift
done

for tool in curl unzip sha256sum iasl python3; do
  command -v "$tool" >/dev/null || { echo "missing tool: $tool" >&2; exit 1; }
done

mkdir -p "$CACHE"
WORK="$(mktemp -d)"
trap 'rm -rf "$WORK"' EXIT

# 1. Fetch and verify every pinned release.
while IFS=$'\t' read -r name url sum; do
  [[ -z "$name" || "$name" == \#* ]] && continue
  if [[ ! -f "$CACHE/$name" ]]; then
    echo "fetch $name"
    curl -fsSL -o "$CACHE/$name.partial" "$url"
    mv "$CACHE/$name.partial" "$CACHE/$name"
  fi
  echo "$sum  $CACHE/$name" | sha256sum -c --quiet - || { echo "checksum mismatch: $name" >&2; exit 1; }
  [[ "$name" == *.zip ]] || { cp "$CACHE/$name" "$WORK/"; continue; }
  mkdir -p "$WORK/${name%.zip}"
  unzip -q "$CACHE/$name" -d "$WORK/${name%.zip}"
  rm -rf "$WORK/${name%.zip}/__MACOSX"
done < "$REPO/tools/sources.tsv"

OCZ="$WORK/OpenCore-1.0.8-$FLAVOR"
OCR="$WORK/OpenCore-1.0.8-RELEASE"   # Sample.plist and the Linux ocvalidate ship in both flavours

# 2. OpenCore skeleton: only the drivers and tools the config uses.
rm -rf "$OUT"
mkdir -p "$OUT/EFI/BOOT" "$OUT/EFI/OC"/{ACPI,Drivers,Kexts,Tools,Resources}
cp "$OCZ/X64/EFI/BOOT/BOOTx64.efi" "$OUT/EFI/BOOT/"
cp "$OCZ/X64/EFI/OC/OpenCore.efi" "$OUT/EFI/OC/"
for d in OpenHfsPlus OpenRuntime ResetNvramEntry; do
  cp "$OCZ/X64/EFI/OC/Drivers/$d.efi" "$OUT/EFI/OC/Drivers/"
done
cp "$OCZ/X64/EFI/OC/Tools/OpenShell.efi" "$OUT/EFI/OC/Tools/"

# 3. ACPI: compile our SSDTs (warnings about the legacy Processor() keyword are expected).
for dsl in "$REPO"/acpi/*.dsl; do
  base="$(basename "${dsl%.dsl}")"
  iasl -vs -p "$OUT/EFI/OC/ACPI/$base" "$dsl" >"$WORK/iasl-$base.log" 2>&1 \
    || { cat "$WORK/iasl-$base.log" >&2; exit 1; }
  grep -q ' 0 Errors' "$WORK/iasl-$base.log" || { cat "$WORK/iasl-$base.log" >&2; exit 1; }
done

# 4. Kexts.
K="$OUT/EFI/OC/Kexts"
cp -R "$WORK/Lilu-1.7.2-RELEASE/Lilu.kext" "$K/"
for x in VirtualSMC SMCProcessor SMCBatteryManager; do
  cp -R "$WORK/VirtualSMC-1.3.8-RELEASE/Kexts/$x.kext" "$K/"
done
cp -R "$WORK/AppleALC-1.9.8-RELEASE/AppleALC.kext" "$K/"
cp -R "$WORK/RestrictEvents-1.1.6-RELEASE/RestrictEvents.kext" "$K/"
cp -R "$WORK/NVMeFix-1.1.3-RELEASE/NVMeFix.kext" "$K/"
cp -R "$WORK/BrightnessKeys-1.0.3-RELEASE/BrightnessKeys.kext" "$K/"
cp -R "$WORK/ECEnabler-1.0.6-RELEASE/ECEnabler.kext" "$K/"
cp -R "$WORK/CpuTopologyRebuild-2.0.2-RELEASE/CpuTopologyRebuild.kext" "$K/"
cp -R "$WORK/VoodooPS2Controller-2.3.7-RELEASE/VoodooPS2Controller.kext" "$K/"
cp -R "$WORK/VoodooI2C-2.9.1-RELEASE/VoodooI2C.kext" "$K/"
cp -R "$WORK/VoodooI2C-2.9.1-RELEASE/VoodooI2CHID.kext" "$K/"
cp -R "$WORK/RealtekRTL8111-V3.0.0/RealtekRTL8111-V3.0.0/Release/RealtekRTL8111.kext" "$K/"
for x in SimpleMtkBtFw SimpleMtkBtPatcher; do
  cp -R "$WORK/SimpleMtkBtFw-1.1.0-RELEASE/$x.kext" "$K/"
done
cp -R "$WORK/BrcmPatchRAM-2.7.2-RELEASE/BlueToolFixup.kext" "$K/"
cp -R "$WORK/USBToolBox-1.2.0-RELEASE/USBToolBox.kext" "$K/"
cp -R "$WORK/WhateverXe-0.9.0-RELEASE/WhateverXe.kext" "$K/"
cp -R "$WORK/AMFIAnchor-0.1.2-Release/AMFIAnchor-0.1.2-Release/AMFIAnchor.kext" "$K/"
mkdir -p "$K/AMFIAnchorInjector.kext/Contents"
cp "$WORK/AMFIAnchorInjector-a53eb2f-Info.plist" "$K/AMFIAnchorInjector.kext/Contents/Info.plist"
if [[ -n "$NULLMOTH" ]]; then
  cp -R "$NULLMOTH/OC/Kexts/AMFIPass.kext" "$K/"
  cp "$NULLMOTH/OC/Tools/NullMothSafe.efi" "$OUT/EFI/OC/Tools/"
fi
cp -R "$WORK/USBToolBox-1.2.0-RELEASE/UTBDefault.kext" "$K/UTBMap.kext"
cp -R "$REPO/kexts/SMCAcerNitro.kext" "$K/"   # our own build (BSD-3), source in kexts/SMCAcerNitro

# USB map, read from Linux sysfs (connect_type = ACPI _UPC/_PLD, peer = USB2/USB3 pair of one socket).
# Connector types: 3 = USB 3 Type-A, 9 = Type-C with switch, 255 = internal.
python3 - "$K/UTBMap.kext/Contents/Info.plist" <<'EOF'
import plistlib, sys
PORTS = {
    # PCH xHCI 8086:51ED (00:14.0)
    "0:20:0": {
        "HS01": (1, 3, "USB-A, USB 2 lane of SS01"),
        "HS02": (2, 9, "USB-C, USB 2 lane (SuperSpeed is on the TCSS xHCI)"),
        "HS03": (3, 3, "USB-A, USB 2 lane of SS02"),
        "HS05": (5, 3, "USB-A, USB 2 lane of SS03"),
        "HS06": (6, 255, "webcam 0408:403A"),
        "HS08": (8, 255, "internal, hardwired in ACPI, nothing seen on it"),
        "HS10": (10, 255, "Bluetooth MT7921 04CA:3802"),
        "SS01": (13, 3, "USB-A"),
        "SS02": (14, 3, "USB-A"),
        "SS03": (15, 3, "USB-A"),
    },
    # TCSS xHCI 8086:A71E (00:0d.0)
    "0:13:0": {
        "SS01": (2, 9, "USB-C, SuperSpeed lanes"),
    },
}
path = sys.argv[1]
with open(path, "rb") as f:
    p = plistlib.load(f)
template = p["IOKitPersonalities"].pop("XHC1")
template.pop("IOPCIClassMatch")
for pci, ports in PORTS.items():
    pers = dict(template)
    pers["IOPropertyMatch"] = {"pcidebug": pci}
    pers["IOProviderMergeProperties"] = {
        "port-count": max(a for a, _, _ in ports.values()).to_bytes(4, "little"),
        "ports": {n: {"port": a.to_bytes(4, "little"), "UsbConnector": t, "Comment": c}
                  for n, (a, t, c) in ports.items()},
    }
    p["IOKitPersonalities"][pci] = pers
with open(path, "wb") as f:
    plistlib.dump(p, f)
EOF

# VoodooI2C 2.9.1 does not match the Alder/Raptor Lake PCH I2C controller (8086:51E8).
# Add it to the Lake controller personality, as Alder Lake laptop EFIs do.
python3 - "$K/VoodooI2C.kext/Contents/Info.plist" <<'EOF'
import plistlib, sys
path = sys.argv[1]
with open(path, "rb") as f:
    p = plistlib.load(f)
pers = p["IOKitPersonalities"]["VoodooI2CPCILakeController"]
ids = pers["IOPCIMatch"].split()
if "0x51e88086&0xFFFCFFFF" not in ids:
    pers["IOPCIMatch"] = " ".join(["0x51e88086&0xFFFCFFFF"] + ids)
with open(path, "wb") as f:
    plistlib.dump(p, f)
EOF

# 5. config.plist.
python3 "$REPO/tools/make_config.py" "$OCR/Docs/Sample.plist" "$OUT/EFI" --stage "$STAGE" "${SSD[@]}" "${SMBIOS[@]}"

# 6. Validate.
OCV="$OCR/Utilities/ocvalidate/ocvalidate.linux"
chmod +x "$OCV"
"$OCV" "$OUT/EFI/OC/config.plist"

echo "built $OUT/EFI ($FLAVOR, stage $STAGE)"
