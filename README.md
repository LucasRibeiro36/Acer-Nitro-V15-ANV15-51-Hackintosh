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
| CPU name | ❌ About This Mac showed “Unknown” with the name patch. The installed profile omits it. |

## Drivers

OpenCore 1.0.8 loads OpenHfsPlus, OpenRuntime and ResetNvramEntry. The default SMBIOS is `MacBookPro16,1`.
The [config generator](tools/make_config.py) sets the load order. The [source list](tools/sources.tsv) pins the downloads.

| Stage | Drivers |
|---|---|
| Both | Lilu, VirtualSMC, SMCProcessor, SMCBatteryManager, ECEnabler, AppleALC, RestrictEvents, NVMeFix, RealtekRTL8111 and BrightnessKeys. |
| Both (input) | VoodooPS2Controller with VoodooPS2Keyboard. VoodooI2C with VoodooGPIO, VoodooI2CServices, VoodooInput and VoodooI2CHID. |
| Installed | WhateverXe, AMFIAnchor and AMFIAnchorInjector for Intel graphics. CpuTopologyRebuild for the hybrid CPU. |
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
