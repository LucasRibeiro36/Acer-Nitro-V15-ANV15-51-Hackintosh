# Acer Nitro V 15 ANV15-51 — this unit

LucasRibeiro36's unit has the same board as kitsuneislife's, an i5-13420H, 16 GB of RAM and Insyde BIOS V1.60.
It reaches the Sequoia desktop with WhateverXe accelerating the Intel UHD on the internal panel.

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
nullmoth 2.9+ in `pitfalls.md`. The 1401 app installed a 3.x driver on this unit.

| Component | Setup on this unit |
|---|---|
| Intel UHD | The installed EFI loads WhateverXe 0.9.0, AMFIAnchor 0.1.2 and AMFIAnchorInjector. Install the WhateverXe-Graphics 0.4.6 package separately in macOS. Apple's TGL driver accelerates the desktop. |
| RTX 3050 | `-nmintelfboff` keeps NMIntelFB off the panel. `nvaccel=1` enables the headless NVIDIA accelerator. Select apps with [nmx-intel's ondemand.sh](https://github.com/kitsuneislife/nmx-intel/blob/main/tools/hybrid/ondemand.sh). RTX rendering still needs verification here. |

The installed EFI includes `-allow3d` and `-disablegfxfirmware` for WhateverXe. It omits `-v` because the
verbose console writes where the TGL accelerator stores its rings. It also omits `-nvoff` because that flag
disables AirportMtkWlan. RestrictEvents uses `revpatch=sbvmm` alone. The `cpuname` patch caused crashes in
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

3. From the repo in macOS, run `bash tools/macos-postinstall.sh` as your user. It builds and installs
   AirportMtkWlan, then prompts for the manual NVIDIA driver install in 1401. Leave the experimental AMD / Intel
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
HS02 is mapped as the USB 2 lane of the USB-C socket. That assignment still needs a physical port test.

CachyOS uses Limine on the Windows ESP. `Misc/BlessOverride` points to `\EFI\limine\limine_x64.efi`
so OpenCore includes it in the picker.

## Status on this unit

| Item | Result |
|---|---|
| Sequoia and internal panel | Installed. Reaches the desktop with Intel UHD acceleration through WhateverXe. |
| OpenCore | Still boots from the USB stick. |
| Wi-Fi and headless RTX | Hybrid configuration applied. Wi-Fi operation and RTX rendering in selected apps are unconfirmed. |
| Sleep | Disabled with `pmset disablesleep 1` during an earlier attempt. Untested with WhateverXe. |
| Bluetooth | SimpleMtkBtFw 1.1.0, SimpleMtkBtPatcher and BlueToolFixup configured. Untested. |
| CPU topology | CpuTopologyRebuild and its HT kernel patch enabled in the installed stage. Result unverified. |
| USB | Port map unverified, including HS02 as USB-C. |
| CPU name | About This Mac shows the processor as unknown. Cosmetic: `revpatch=cpuname` would set it but crashes System Settings on this route (RestrictEvents 1.1.6, the latest release). |
