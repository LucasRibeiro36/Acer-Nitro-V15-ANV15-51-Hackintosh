# Acer Nitro V 15 ANV15-51 — this unit

LucasRibeiro36's unit has the same board as kitsuneislife's, an i5-13420H, 16 GB of RAM and Insyde BIOS V1.60.
It runs macOS Sequoia 15.8.4 and reaches the desktop with WhateverXe accelerating the Intel UHD on the internal panel.

## BIOS and NVMe

VMD Controller was enabled. The NVMe drive sat behind VMD, so the macOS installer could not see it.
With Windows already installed, change the storage mode in this order:

1. In Windows, open Command Prompt as administrator and run `bcdedit /set {current} safeboot minimal`.
2. Restart into BIOS. On the **Main** tab, press **Ctrl+S** to reveal **VMD Controller**. Disable it and save.
3. Boot Windows once in Safe Mode. In an administrator Command Prompt, run `bcdedit /deletevalue {current} safeboot`. Restart Windows normally.

For macOS, disable **Fast Boot** and **Secure Boot**. TPM/PTT and VT-d can stay enabled.

## Early boot

| Symptom on this unit | Cause | Change in OpenCore |
|---|---|---|
| Hang just after `EXITBS:START`, before any verbose text | `CPUID.1 EBX[23:16]` reports 64. With `ProvideCurrentCpuInfo`, cores per package is 128. Integer division gives `64 / 128 = 0`, which XNU then uses as a divisor. | In `Kernel/Emulate`, set byte 6 (zero-based) of `Cpuid1Data` to `0x80` and byte 6 of `Cpuid1Mask` to `0xFF`. The field now reports 128. |
| Next boot reached a page fault at `CR2 = 0xFF0A004C` | `DevirtualiseMmio` unmapped the region starting at `0xFF000000`. Early boot reads from that region. | Keep the quirk enabled and add `0xFF000000` to `Booter/MmioWhitelist`, as in the ANV15-52 EFI. |

The CPUID failure is described in [acidanthera/bugtracker#2568](https://github.com/acidanthera/bugtracker/issues/2568).
The ANV15-52 showed the same hang in [Thatisjigen/acer-nitro-anv15-52-macos#1](https://github.com/Thatisjigen/acer-nitro-anv15-52-macos/issues/1).

## Hybrid graphics

The upstream setup used the RTX 3050 for the whole desktop and NMIntelFB for the Intel-wired panel.
That gave a black screen here. The nmx-intel project records hangs and black screens with NMIntelFB on
nullmoth 2.9+ in `pitfalls.md`. This unit runs nullmoth 3.4.1 in hybrid mode.

| Component | Setup on this unit |
|---|---|
| Intel UHD | The installed EFI loads WhateverXe 0.9.0, AMFIAnchor 0.1.2 and AMFIAnchorInjector. Install the WhateverXe-Graphics 0.4.6 package separately in macOS. Apple's TGL driver accelerates the desktop. Intel UHD reports Metal 2. Three Geekbench GPU tests score zero: Face Tracking, Super Resolution and Particle Physics. |
| RTX 3050 | `-nmintelfboff` keeps NMIntelFB off the panel. `nvaccel=1` enables the headless NVIDIA accelerator. The RTX reports Metal 3. The sysctl value is `debug.nvaccel_headless = 1`. |

Intel UHD is the default GPU. To use the RTX, allow the process that runs the workload in
[nmx-intel's ondemand.sh](https://github.com/kitsuneislife/nmx-intel/blob/main/tools/hybrid/ondemand.sh).
For Geekbench 7, allow the worker process `geekbench_avx2`. Then select the RTX inside the app.
The RTX 3050 scored 45,627 in the GPU Metal benchmark.

The HDMI port is wired to the RTX. Booting without a monitor created no framebuffer.
Booting with a monitor connected remains untested. The test flags `nvfb=1 nvfbheads=4` are
only on the USB stick. They are absent from `tools/make_config.py`.

The installed EFI includes `-allow3d` and `-disablegfxfirmware` for WhateverXe. It omits `-v` because the
verbose console writes where the TGL accelerator stores its rings.
RestrictEvents uses `revpatch=sbvmm` alone. The `cpuname` patch caused crashes in
System Settings and `system_profiler` on the WhateverXe route.

## Installed EFI and post-install

1. Build the installed EFI on Linux with your private SMBIOS JSON. For the first build, omit `--nullmoth` if
   1401 has yet to prepare an EFI. Boot macOS with the installed EFI.
2. In macOS, identify the USB stick and mount its EFI System Partition (ESP). Replace `diskXs1` with the
   stick's EFI partition from the first command.

   ```sh
   diskutil list external
   sudo diskutil mount diskXs1
   ```

3. From the repo in macOS, run `bash tools/macos-postinstall.sh` as your user. It installs the Sequoia Wi-Fi-only
   AirportMtkWlan release in `/Library/Extensions`, then prompts for the manual NVIDIA driver install in 1401. Leave the experimental AMD / Intel
   driver off. Rerun the script after each requested reboot. It skips NMIntelFB.
4. For the full build, supply the `EFI` directory that 1401 updated. It contains `OC/Kexts/AMFIPass.kext`
   and `OC/Tools/NullMothSafe.efi`. These PolyForm Noncommercial files are kept out of the repo.
   The build copies both, enables AMFIPass and adds the two NVIDIA recovery entries to the picker.

   ```sh
   tools/build.sh --stage installed --smbios /path/to/smbios.json --nullmoth /path/to/1401/EFI
   ```

   The result is in `build/EFI`.

## USB and boot picker

[build.sh](../tools/build.sh) generates UTBMap.kext from a port table recorded under Linux using ACPI
`_UPC`, sysfs `connect_type` and USB 2/3 peer information. USBToolBox applies it in the installed stage.
Physical tests confirmed the USB 2 port map, including HS02 for the USB-C socket. HS10 is the Bluetooth port.
Every port works with a keyboard, an iPhone and a mouse. SuperSpeed was not measured with a USB 3 device.

CachyOS uses Limine on the Windows ESP. `Misc/BlessOverride` points to `\EFI\limine\limine_x64.efi`
so OpenCore includes it in the picker.

## Wi-Fi and sleep

The installed driver is Arxusion's official Wi-Fi-only build for Sequoia,
`AirportMtkWlan-Sequoia-WiFi-v2.4.7.zip` from [Arxusion/AirportMtkWlan](https://github.com/Arxusion/AirportMtkWlan).
It connects over Wi-Fi 6 (802.11ax).

| AirportMtkWlan build | Wake behavior | Boot arguments |
|---|---|---|
| 1.5.0 (nmx-intel) | The card stayed powered during sleep. The driver forced a firmware reload on wake, then failed to enable the card. | `-nvoff` disabled Wi-Fi. |
| 2.4.7 (Arxusion) | Wi-Fi returned automatically in both tests. One included DarkWake. The other lasted 27 minutes. Bluetooth also returned in both. | `-mtkwlanoff` disables Wi-Fi. Wi-Fi stays on with `-nvoff`. |

The installed profile in `tools/make_config.py` sets `-mtknobtsubsysreset -mtkbtportresetoff`.
Without these flags, AirportMtkWlan 2.4.7 resets the Lite-On Bluetooth controller (`04ca:3802`).

AirDrop does not work with the Wi-Fi-only package. It lacks AWDL. On 15.8.4, AirDrop would require
switching Bluetooth to AirportMtkBtFw and adjusting the AirportMtkBtPatcher patterns.
That setup was set aside because it is unstable.

## Bluetooth

[make_config.py](../tools/make_config.py) writes both variables under `7C436110-AB2A-4BBB-A880-FE41995C9F82`.
It lists both names in NVRAM `Delete` and sets them as zero-filled `Data` in `Add`.

| Variable | Data in Add |
|---|---|
| `bluetoothInternalControllerInfo` | 14 zero bytes |
| `bluetoothExternalDongleFailed` | 1 zero byte |

Bluetooth audio works. With these settings, Bluetooth reports state `On` and chipset `THIRD_PARTY_DONGLE`.
The controller uses firmware `BT_RAM_CODE_MT7961_1_2_hdr.bin` and USB ID `04CA:3802`.

## Internal microphone

The internal microphone does not work with AppleALC (`alcid=11`). It is a digital microphone (DMIC)
on the SOF DSP, outside the ALC245 HDA codec.

| Linux measurement | Result |
|---|---|
| Audio hardware | Raptor Lake-P cAVS, PCI ID `8086:51CA`, subsystem `1025:171E`. HDA codec is ALC245. |
| NHLT capture endpoint | One DMIC endpoint. Two channels at 48 kHz, 16 bit. |
| Microphone array | Two subcardioid front-panel mics at −33 mm and +33 mm. |
| PDM routing | `ts_group[0]=0xffffff10` maps mic A and mic B of PDM0. The blob also configures PDM1, which the channel map leaves unused. |
| SOF capture | A test recording reached about −11 dBFS RMS on both channels with Dmic0 at full gain. At the default −47 dB gain, capture was nearly silent. |

LatSOFAudio 1.1.29 from Thatisjigen's LatSOF-Audio (branch `acer/current`) is installed in
`/Library/Extensions`. It expects two DMICs on PDM0. After each wake, the local `latsof-wake`
LaunchDaemon restarts the DSP. It writes `auto=0` to the `kern.latsof_lab` sysctl, waits, then writes
`auto=1`. Recording works after wake with this service.

Only the USB stick sets `latsof_auto=0` for testing. The boot argument `-latsofoff` disables the kext.
Neither argument is in `tools/make_config.py`.

## Brightness

The installed stage alone adds [SSDT-PNLF.dsl](../acpi/SSDT-PNLF.dsl) alongside the existing BrightnessKeys kext.
The SSDT defines `\_SB.PC00.GFX0.PNLF` with `_HID` set to `APP0002` and `_CID` to `backlight`.
Its `_UID` is 19 (`0x13`) for the WhateverXe profile. Its `_STA` reports the device present only under `_OSI ("Darwin")`.

See [b00t0x/WhateverXe#211](https://github.com/b00t0x/WhateverXe/issues/211) and [mrgoba5/Acer-Nitro-Lite-16-Hackintosh-Tahoe](https://github.com/mrgoba5/Acer-Nitro-Lite-16-Hackintosh-Tahoe).

## Performance mode and EC controls

Before: macOS held the CPU at ~22–25 W under load. The firmware stayed in its balanced table (PL1 25 W) and XCPM
asked for a low HWP `desired` and EPP 128. Unplugging and replugging the cable after a manual mode change was the only
fix, until the next sleep.

Now, with [SMCAcerNitro](../kexts/SMCAcerNitro), on AC:
- Boot (+20 s), wake (+3 s) and cable plugged in (+3 s): `GDDV` if `IDPF` ≠ 0x55, `WMBH 0x16` mode 1, 2 s, mode 4,
  then the HWP re-apply timer (`desired`=0, EPP=0 in 0x774, every 1 s on cores XCPM rewrote; XCPM rewrites every ~4 s).
  On P-cores the timer also sets `max` 58 (capped by 0x771), since XCPM's 46 is only ~3.6 GHz in P-core units.
- Wake keeps `IDPF` at 0x55 but drops the MMIO PL1 to 25 W, so the mode change runs again after every wake.
- On battery nothing runs (`kern.acernitro.log` shows `on battery, skipped`).
- Measured: 34.6–38.1 W for 3 minutes of load on all 12 threads, PL1 55 W in MSR and MMIO, tau 56 s.
- With the P-core scaling (Etapa 16): 4.5 GHz on the P-cores with 1 or 12 busy threads (was 3.6 GHz), E-cores 3.4 GHz,
  43–45 W for ~15 s on all 12 threads, package ~76 °C.
- Also through the kext: fan auto / max / manual, 80 % battery limit, USB charging when off, keyboard backlight
  timeout, fan speeds and EC temperatures in Stats.
- Off switches: `kern.acernitro.autoperf=0` or `-acernitroautooff` (automation), `kern.acernitro.hwpboost=0` or
  `-acernitrohwpoff`, `kern.acernitro.pscale=0` or `-acernitropscaleoff`, `-acernitrogddvoff`, `-acernitroperfoff` (all controls), `-acernitrooff` (the kext).

- Start: the kext has its own Lilu load routine. The SDK one used `IOLockTryLock` and gave up when another plugin held
  Lilu's lock at that moment; that race was the old intermittent failure to start (seen on a battery boot).
- Only a real wake (after `setPowerState(0)`) counts as wake; events that land together run one sequence; the boost
  retries for up to 60 s until XCPM enables HWP. Each sequence logs its event and the final state.
- Fans in max or manual go back to auto after `fan_timeout` seconds without a command (120 by default, 15 while the
  app runs); every revert is logged.

Full test log (Etapas 1–18): [TESTE-MAC.md](acer-manager/TESTE-MAC.md).

## AcerNitroMenu

Menu bar app for the kext ([apps/AcerNitroMenu](../apps/AcerNitroMenu), Swift, macOS 13+, builds with the Command Line
Tools). Panel with the performance state in words, package power, PL1, temperatures and RPM; fans (auto, max, fixed,
temperature curve, 95 °C protection); battery limit, USB charging, keyboard backlight; the kext log. It writes through
`sudo -n sysctl` limited by `/etc/sudoers.d/acernitro` to 166 exact commands. Tested on this unit: 15 tests, 13 passed,
2 partial and fixed (see `RELATORIO-MAC-2026-12-28.md` and `ROTEIRO-MAC.md` there). Starts at login.

## OpenCore on the internal SSD

macOS has no ESP of its own here (the APFS SSD is nvme1n1). OpenCore lives in `\EFI\OC` on CachyOS's ESP (nvme0n1p1,
mounted at `/boot`), next to Limine, which keeps `\EFI\BOOT` and stays first in the boot order. A firmware entry
`OpenCore` points to `\EFI\OC\OpenCore.efi`. Created with `--create-only` it stayed out of BootOrder and the Insyde
F12 menu did not list it: `efibootmgr --bootnext` boots it once, and adding it at the end of BootOrder keeps Limine
as the default. Build it with `tools/build.sh --stage installed --ssd …`: logging off (Target 0; the DEBUG log wrote
every line at 72–214 ms and held the picker back 30 s or more) and `ResetNvramEntry --preserve-boot` (Reset NVRAM keeps the firmware's boot entries). Steps, backup
and the way back: [opencore-ssd.md](opencore-ssd.md). The USB stick stays as the spare.

## Status on this unit

| Item | Result |
|---|---|
| Sequoia and internal panel | 15.8.4 installed. Reaches the desktop with Intel UHD acceleration through WhateverXe. |
| OpenCore | Boots from the internal SSD (`/boot/EFI/OC`, shared ESP with Limine); the USB stick is the spare. |
| Hybrid graphics | Confirmed. Intel UHD (Metal 2) scores zero in three Geekbench GPU tests. The headless RTX 3050 (Metal 3) scored 45,627 in Geekbench 7 GPU Metal. |
| HDMI | RTX port. No framebuffer at boot without a monitor. Boot with a monitor connected untested. |
| Wi-Fi | Wi-Fi 6 with AirportMtkWlan 2.4.7. Reconnected automatically after 2 of 2 sleeps. |
| AirDrop | Unavailable. The Wi-Fi-only build lacks AWDL. |
| Sleep | Previously disabled with `pmset disablesleep 1`. Slept and woke successfully in one 10-second test. Wi-Fi and Bluetooth returned after two more sleeps, one with DarkWake and one lasting 27 minutes. |
| Bluetooth | Turns on with SimpleMtkBtFw 1.1.0, SimpleMtkBtPatcher, BlueToolFixup and the NVRAM settings above. Bluetooth audio works. |
| Webcam | Works. |
| Internal microphone | Does not work with AppleALC. LatSOFAudio 1.1.29 installed. The `latsof-wake` service restarts the DSP after wake. Works, including after wake. |
| Internal speakers | Work. |
| Ethernet | RTL8111 works. |
| Brightness | Works with SSDT-PNLF (`_UID` 19 / `0x13`) and BrightnessKeys. |
| Fn keys | Work. |
| Keyboard and touchpad | Work. |
| Battery status | Works. |
| CPU power | ~25 W at the start; 35–39 W sustained under load on AC with SMCAcerNitro; 43–49 W with the P-core scaling (P-cores at 4.5 GHz). |
| Fans and EC sensors | Fan speeds and EC temperatures in Stats; fan, battery limit, USB charging and backlight controls through `kern.acernitro.*` and the AcerNitroMenu app. |
| CPU topology | CpuTopologyRebuild and its HT kernel patch enabled in the installed stage. Result unverified. |
| USB | USB 2 map confirmed, including HS02 for USB-C and HS10 for Bluetooth. Every port works with a keyboard, an iPhone and a mouse. SuperSpeed not measured with a USB 3 device. |
| CPU name | `revpatch=cpuname` showed “Unknown” in About This Mac in an earlier test. It is back in the installed boot-args; not rechecked. |
