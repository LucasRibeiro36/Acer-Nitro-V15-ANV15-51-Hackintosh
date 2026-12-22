# Acer Nitro V 15 (ANV15-51) — macOS Sequoia 15.8.4

LucasRibeiro36's unit runs Sequoia 15.8.4 with hybrid graphics. Intel UHD draws the desktop with WhateverXe.
The headless RTX 3050 renders selected apps with nullmoth 3.4.1.

> This EFI is a fork of [kitsuneislife's EFI](https://github.com/kitsuneislife/Acer-Nitro-V15-ANV15-51-Hackintosh).
> The upstream NMIntelFB route fails on this unit with nullmoth 2.9+. See [this unit's setup and test results](docs/this-unit.md).

![Desktop on the upstream unit](docs/img/desktop.png)

*Upstream unit's desktop*

## How the graphics work

Intel UHD drives the internal panel with Metal 2. To use the RTX 3050 for Metal 3, allow the app's worker process
with [ondemand.sh](https://github.com/kitsuneislife/nmx-intel/blob/main/tools/hybrid/ondemand.sh). Then select the RTX in the app.
HDMI is wired to the RTX. Booting with a monitor connected still needs a test.

## Status

| Item | Result |
|---|---|
| Hybrid graphics | ✅ Intel UHD drives the desktop. The headless RTX scored 45,627 in Geekbench 7 GPU Metal. |
| Brightness | ✅ Works with SSDT-PNLF and BrightnessKeys. |
| Fn keys | ✅ Working. |
| Keyboard and touchpad | ✅ Working. |
| Battery status | ✅ Working. |
| Ethernet | ✅ RTL8111 works. |
| Wi-Fi 6 | ✅ Reconnected automatically after both wake tests. |
| Bluetooth | ✅ Audio works. Bluetooth also returned after both wake tests. |
| Webcam | ✅ Working. |
| Internal speakers | ✅ Working. |
| Internal microphone | ✅ LatSOFAudio, with the `latsof-wake` service restarting the DSP after wake. |
| Sleep | ✅ Sleep and wake worked, including a 27-minute sleep. |
| USB | ✅ Every port works with a keyboard, an iPhone and a mouse. SuperSpeed not measured with a USB 3 device. |
| HDMI | ⏳ Boot with a monitor connected is untested. |
| AirDrop | ❌ The Wi-Fi-only build lacks AWDL. |
| OpenCore | ✅ Boots from USB. |
| CPU topology | ⏳ CpuTopologyRebuild and the HT patch are enabled. The result is unverified. |
| CPU name | ⏳ `revpatch=cpuname` is back in the installed boot-args. About This Mac not rechecked. |

## Performance mode and EC controls (SMCAcerNitro)

[SMCAcerNitro](kexts/SMCAcerNitro) is this fork's own VirtualSMC plugin (BSD-3, built on Linux). It talks to the
firmware only through the ACPI/WMI methods the BIOS already has (`IETM.GDDV`, `WMBH`, `WMBE`, `WMAA`); it never writes
EC RAM directly, and its only MSR write is `IA32_HWP_REQUEST` (0x774).

What it does on this unit (Sequoia 15.8.4, tested):
- **Sensors**: both fan speeds and the EC CPU/GPU temperatures in SMC (Stats shows them), read-only.
- **Controls** (`sysctl kern.acernitro.*`): fans auto / max / manual (back to auto after 120 s without a command, at
  sleep and at shutdown), 80 % battery limit, USB charging when off, keyboard backlight timeout.
- **Performance mode**, two parts, both needed:
  1. Firmware: `GDDV` (only if `IDPF` is not 0x55) and `WMBH 0x16` mode 1, 2 s, mode 4 → PL1 55 W (tau 56 s),
     PL2 115 W in MSR 0x610 and in MMIO.
  2. macOS: XCPM keeps asking for a low `desired` and EPP 128; a 1 s timer re-applies `desired`=0 and EPP=0 in 0x774
     on every core it rewrote. On P-cores it also raises `max` to 58 (≈ 4.6 GHz, capped by 0x771): XCPM's 46 counts
     100 MHz units, but a P-core unit is ~78.7 MHz, so 46 meant ~3.6 GHz.
- **Automation**, on AC only: at boot (+20 s), at wake (+3 s) and when the cable is plugged in (+3 s, EC +0x40 bit 0).
  Result: 35–39 W sustained under load, against ~25 W before, without unplugging and replugging the cable. With the
  P-core scaling: 4.5 GHz on the P-cores with 1 or 12 busy threads, 43–45 W for ~15 s on all 12 threads (~76 °C).
- **Log**: `sysctl -n kern.acernitro.log` keeps the last 24 messages (kexts injected by OpenCore often miss `dmesg`).

How to turn each part off:

| What | Live | Boot-arg |
|---|---|---|
| Automation (boot, wake, cable) | `sysctl -w kern.acernitro.autoperf=0` | `-acernitroautooff` |
| HWP re-apply (part 2) | `sysctl -w kern.acernitro.hwpboost=0` (restores the saved values) | `-acernitrohwpoff` |
| P-core `max` 58 | `sysctl -w kern.acernitro.pscale=0` | `-acernitropscaleoff` |
| `GDDV` | — | `-acernitrogddvoff` |
| Every control sysctl (sensors stay) | — | `-acernitroperfoff` |
| The whole kext | — | `-acernitrooff` |

Open: the `AcerNitroMenu` app, and the exact cause of an old failure to start on battery. Notes and the test log:
[docs/acer-manager](docs/acer-manager) (start with [TESTE-MAC.md](docs/acer-manager/TESTE-MAC.md) and
[PL1-MACOS.md](docs/acer-manager/PL1-MACOS.md)). Ideas taken from NitroSense-macOS (GPL-3.0) and HybridPM are cited
there as references; no code was copied.

## Drivers

OpenCore 1.0.8 loads OpenHfsPlus, OpenRuntime and ResetNvramEntry. The default SMBIOS is `MacBookPro16,1`.
The [config generator](tools/make_config.py) sets the load order. The [source list](tools/sources.tsv) pins the downloads.

| Stage | Drivers |
|---|---|
| Both | Lilu, VirtualSMC, SMCProcessor, SMCBatteryManager, ECEnabler, AppleALC, RestrictEvents, NVMeFix, RealtekRTL8111 and BrightnessKeys. |
| Both (input) | VoodooPS2Controller with VoodooPS2Keyboard. VoodooI2C with VoodooGPIO, VoodooI2CServices, VoodooInput and VoodooI2CHID. |
| Installed | WhateverXe, AMFIAnchor and AMFIAnchorInjector for Intel graphics. CpuTopologyRebuild for the hybrid CPU. SMCAcerNitro (this repo). |
| Installed (Bluetooth and USB) | SimpleMtkBtFw, SimpleMtkBtPatcher and BlueToolFixup. USBToolBox applies the generated UTBMap. |
| Installed with `--nullmoth` | AMFIPass from the EFI prepared by 1401. NullMothSafe adds the NVIDIA recovery entries. |

## Build and install

On Linux, build the installer EFI with your private SMBIOS JSON. Each build writes to `build/EFI`.

```sh
tools/build.sh --stage installer --smbios /path/to/smbios.json
```

For the first macOS boot after installation, build with `--stage installed`. In macOS, mount the USB stick's EFI partition.
Run the [post-install script](tools/macos-postinstall.sh) as your user. Follow its prompts to install the NVIDIA driver in 1401.
Rerun the script after each requested reboot. Install the WhateverXe-Graphics package separately.

```sh
bash tools/macos-postinstall.sh
```

On Linux, rebuild the installed EFI with the EFI directory that 1401 updated.

```sh
tools/build.sh --stage installed --smbios /path/to/smbios.json --nullmoth /path/to/1401/EFI
```

## Wi-Fi

The post-install script installs [Arxusion's official AirportMtkWlan 2.4.7](https://github.com/Arxusion/AirportMtkWlan)
in `/Library/Extensions`. This is the Wi-Fi-only build for Sequoia. Version 1.5.0 failed to bring Wi-Fi back after wake.

The installed profile already sets `-mtknobtsubsysreset -mtkbtportresetoff` to prevent resets of the Bluetooth controller.
The config enables `DisableIoMapper`. Use `-mtkwlanoff` to disable Wi-Fi.

## Not included

No Apple software and no SMBIOS identifiers: generate your own serial, MLB, ROM and SystemUUID.

## Credits

- acidanthera for [OpenCore](https://github.com/acidanthera/OpenCorePkg) and kexts.
- [nullmoth](https://github.com/nullmoth/nvidia-macos-driver) for the NVIDIA driver.
- VoodooI2C for touchpad support.
- [flxxxxddd](https://github.com/flxxxxddd/SimpleMtkWlan) and the SimpleMtkWlan authors.
- [Dortania](https://dortania.github.io/) for the OpenCore guides.
- b00t0x for [WhateverXe](https://github.com/b00t0x/WhateverXe) and [AMFIAnchor](https://github.com/b00t0x/AMFIAnchor).
- Arxusion for [AirportMtkWlan 2.4.7](https://github.com/Arxusion/AirportMtkWlan).
- Thatisjigen for [LatSOF-Audio](https://github.com/Thatisjigen/LatSOF-Audio).
- kitsuneislife for [nmx-intel](https://github.com/kitsuneislife/nmx-intel) and the original EFI.

Research and education only. Use at your own risk.

<div align="center">
  <img src="claude.png" width="300" height="300">
  <p>kitsuneislife, 2026</p>
</div>
