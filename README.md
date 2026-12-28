# Acer Nitro V 15 (ANV15-51) — macOS Sequoia 15.8.4

LucasRibeiro36's unit runs Sequoia 15.8.4 on bare metal with hybrid graphics. Intel UHD draws the desktop with
WhateverXe; the headless RTX 3050 renders selected apps with nullmoth 3.4.1. OpenCore boots from the internal SSD
(next to CachyOS's Limine). This fork adds its own kext, [SMCAcerNitro](kexts/SMCAcerNitro), for the fans, the EC
sensors, the battery limit and a working performance mode, and a menu bar app, [AcerNitroMenu](apps/AcerNitroMenu).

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
| Performance mode | ✅ PL1 55 W and P-cores at 4.5 GHz on AC, automatic at boot, wake and cable (SMCAcerNitro). |
| Fans, battery limit, EC sensors | ✅ Through SMCAcerNitro and the AcerNitroMenu app. |
| AirDrop | ❌ The Wi-Fi-only build lacks AWDL. |
| OpenCore | ✅ Boots from the internal SSD (shared ESP with Limine, [guide](docs/opencore-ssd.md)); USB stick as spare. |
| CPU topology | ⏳ CpuTopologyRebuild and the HT patch are enabled. The result is unverified. |
| CPU name | ⏳ `revpatch=cpuname` is back in the installed boot-args. About This Mac not rechecked. |

## Performance mode and EC controls (SMCAcerNitro)

[SMCAcerNitro](kexts/SMCAcerNitro) is this fork's own VirtualSMC plugin (BSD-3, built on Linux). It talks to the
firmware only through the ACPI/WMI methods the BIOS already has (`IETM.GDDV`, `WMBH`, `WMBE`, `WMAA`); it never writes
EC RAM directly, and its only MSR write is `IA32_HWP_REQUEST` (0x774).

What it does on this unit (Sequoia 15.8.4, tested):
- **Sensors**: both fan speeds and the EC CPU/GPU temperatures in SMC (Stats shows them), read-only.
- **Controls** (`sysctl kern.acernitro.*`): fans auto / max / manual (back to auto after `fan_timeout` seconds
  without a command, 120 by default, and at sleep and shutdown; every revert is logged), 80 % battery limit, USB
  charging when off, keyboard backlight timeout, package power (`pkg_mw`).
- **Performance mode**, two parts, both needed:
  1. Firmware: `GDDV` (only if `IDPF` is not 0x55) and `WMBH 0x16` mode 1, 2 s, mode 4 → PL1 55 W (tau 56 s),
     PL2 115 W in MSR 0x610 and in MMIO.
  2. macOS: XCPM keeps asking for a low `desired` and EPP 128; a 1 s timer re-applies `desired`=0 and EPP=0 in 0x774
     on every core it rewrote. On P-cores it also raises `max` to 58 (≈ 4.6 GHz, capped by 0x771): XCPM's 46 counts
     100 MHz units, but a P-core unit is ~78.7 MHz, so 46 meant ~3.6 GHz.
- **Automation**, on AC only: at boot (+20 s), after a real wake (+3 s) and when the cable is plugged in (+3 s, EC
  +0x40 bit 0). Events that land together run one sequence, and the HWP part retries until XCPM enables HWP.
  Result under load on all 12 threads: ~25 W at the start of the project, 35–39 W with parts 1 and 2, 43–49 W with the
  P-core scaling (P-cores at 4.5 GHz, ~76 °C).
- **Start**: its own Lilu load routine. The SDK one gave up (`IOLockTryLock`) when another plugin held Lilu's lock at
  that instant; that race was the old intermittent "kext loaded, no instance" failure, first seen on a battery boot.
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

Notes and the test log (Etapas 1–18): [docs/acer-manager](docs/acer-manager) (start with
[TESTE-MAC.md](docs/acer-manager/TESTE-MAC.md) and [PL1-MACOS.md](docs/acer-manager/PL1-MACOS.md)). Ideas taken from
NitroSense-macOS (GPL-3.0) and HybridPM are cited there as references; no code was copied.

## AcerNitroMenu

[apps/AcerNitroMenu](apps/AcerNitroMenu) is a SwiftUI menu bar app for the kext (macOS 13+, builds with the Command
Line Tools: `./build.sh`, then `./install.sh`). It shows the real state in words ("Desempenho máximo ativo: PL1 55 W,
núcleos P até 4,6 GHz", "Na bateria, automação pausada"), package power, temperatures and RPM; sets the fans (auto,
max, fixed, temperature curve, with 95 °C protection and a keep-alive so a hung app falls back to auto), the battery
limit, USB charging and the keyboard backlight; and shows the kext log. Writes go through `sudo -n sysctl`, limited by
a sudoers rule to exact commands. A build from the Mac is in `release/`; the test report and screenshots are there too.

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

For OpenCore on the internal ESP (next to Limine) add `--ssd`: logging off (the DEBUG log made the picker wait 30 s or more) and `ResetNvramEntry --preserve-boot`.
Steps, backup and the way back: [docs/opencore-ssd.md](docs/opencore-ssd.md).

## Repository layout

| Path | What |
|---|---|
| `tools/` | EFI generator (`build.sh`, `make_config.py`, pinned `sources.tsv`) and the macOS post-install script |
| `kexts/SMCAcerNitro` | the kext's source, Linux cross-build script and checks; `kexts/SMCAcerNitro.kext` is the current build |
| `apps/AcerNitroMenu` | the menu bar app, its Mac test script and report, screenshots, history and a release build |
| `efi-historico/` | reference EFIs (pscale, gui2, gui3, gui4, ssd): config with PlatformInfo zeroed, SSDTs, kext, hash list |
| `docs/` | this unit, the performance-mode work, the SSD guide, [third-party sources](docs/FONTES.md) |
| `docs/notas/` | the raw working notes from Linux and the Mac (Wi-Fi, microphone, RTX, AirDrop, CPU, EC), in Portuguese |

## Wi-Fi

The post-install script installs [Arxusion's official AirportMtkWlan 2.4.7](https://github.com/Arxusion/AirportMtkWlan)
in `/Library/Extensions`. This is the Wi-Fi-only build for Sequoia. Version 1.5.0 failed to bring Wi-Fi back after wake.

The installed profile already sets `-mtknobtsubsysreset -mtkbtportresetoff` to prevent resets of the Bluetooth controller.
The config enables `DisableIoMapper`. Use `-mtkwlanoff` to disable Wi-Fi.

## Not included

No Apple software, no third-party binaries beyond the kext this repo builds, and no SMBIOS identifiers: generate
your own serial, MLB, ROM and SystemUUID. Third-party clones and packages used during the work are listed in
[docs/FONTES.md](docs/FONTES.md).

## Credits

- acidanthera for [OpenCore](https://github.com/acidanthera/OpenCorePkg) and kexts.
- [nullmoth](https://github.com/nullmoth/nvidia-macos-driver) for the NVIDIA driver.
- VoodooI2C for touchpad support.
- [flxxxxddd](https://github.com/flxxxxddd/SimpleMtkWlan) and the SimpleMtkWlan authors.
- [Dortania](https://dortania.github.io/) for the OpenCore guides.
- b00t0x for [WhateverXe](https://github.com/b00t0x/WhateverXe) and [AMFIAnchor](https://github.com/b00t0x/AMFIAnchor).
- Arxusion for [AirportMtkWlan 2.4.7](https://github.com/Arxusion/AirportMtkWlan).
- Thatisjigen for [LatSOF-Audio](https://github.com/Thatisjigen/LatSOF-Audio).
- 0x7375646F for [Linuwu-Sense](https://github.com/0x7375646F/Linuwu-Sense) and PXDiv for [Div-Acer-Manager-Max](https://github.com/PXDiv/Div-Acer-Manager-Max): the WMI method ids SMCAcerNitro uses.
- kitsuneislife for [nmx-intel](https://github.com/kitsuneislife/nmx-intel) and the original EFI.

Research and education only. Use at your own risk.

<div align="center">
  <img src="claude.png" width="300" height="300">
  <p>kitsuneislife, 2026</p>
</div>
