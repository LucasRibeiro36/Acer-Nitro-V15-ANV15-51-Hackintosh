# Fontes de terceiros

Clones, pacotes e binários usados no trabalho e deixados fora do repositório (licença, tamanho ou código da Apple).
Cada linha diz de onde vem e em que versão, para refazer a pasta de trabalho.

## Clones (repositório e commit)

| Repositório | Commit | Pasta de trabalho |
|---|---|---|
| https://github.com/0x7375646F/Linuwu-Sense | `4483b6c` | `acer-manager/src/Linuwu-Sense` (616K) |
| https://github.com/Arxusion/AirportMtkWlan | `94205dd` | `(mac) airdrop/src` (71M); `airdrop/src` (71M) |
| https://github.com/Luminous418/GigabyteSSTMicrophone | `5c10763` | `(mac) mic/GigabyteSSTMicrophone` (572K); `mic/GigabyteSSTMicrophone` (572K) |
| https://github.com/PXDiv/Div-Acer-Manager-Max | `6f0edf3` | `acer-manager/src/Div-Acer-Manager-Max` (1,7M) |
| https://github.com/PXDiv/Div-Linuwu-Sense | `9b69dec` | `acer-manager/src/Div-Linuwu-Sense` (380K) |
| https://github.com/Thatisjigen/IntelHybridCores | `1b94691` | `acer-manager/src/IntelHybridCores` (244K) |
| https://github.com/Thatisjigen/LatSOF-Audio | `493bd2d` | `(mac) mic/LatSOF-Audio-acer` (2,5M); `mic/LatSOF-Audio-acer` (2,5M) |
| https://github.com/Thatisjigen/NitroSense-macOS | `efb14d4` | `acer-manager/src/NitroSense-macOS` (7,6M) |
| https://github.com/Thatisjigen/acer-nitro-anv15-52-macos | `e06be8c` | `(mac) mic/acer-nitro-anv15-52-macos` (1,1M); `acer-manager/src/acer-nitro-anv15-52-macos` (1,1M); `mic/acer-nitro-anv15-52-macos` (1,1M) |
| https://github.com/acidanthera/BrcmPatchRAM | `eea2846` | `(mac) airdrop/ref/brcm` (20M); `airdrop/ref/brcm` (20M) |
| https://github.com/acidanthera/Lilu | `05001c3` | `acer-manager/src/Lilu` (27M) |
| https://github.com/acidanthera/Lilu | `e4748cc` | `(mac) cpu/src-lilu` (27M) |
| https://github.com/acidanthera/MacKernelSDK | `3f75008` | `(mac) airdrop/src/MacKernelSDK` (16M); `airdrop/src/MacKernelSDK` (16M) |
| https://github.com/acidanthera/RestrictEvents | `3ff8491` | `(mac) cpu/src-restrictevents` (208K) |
| https://github.com/acidanthera/VirtualSMC | `b15991d` | `(mac) cpu/src-vsmc` (27M) |
| https://github.com/acidanthera/VirtualSMC | `ebea726` | `acer-manager/src/VirtualSMC` (25M) |
| https://github.com/b00t0x/CpuTopologyRebuild | `7f5d0d6` | `(mac) cpu/src-ctr` (248K) |
| https://github.com/chxnathanaels/RaptorLake_IntelDSP_Hackintosh | `7aa8ec1` | `(mac) mic/RaptorLake_IntelDSP_Hackintosh` (2,1M); `mic/RaptorLake_IntelDSP_Hackintosh` (2,1M) |
| https://github.com/swiftlang/swift-corelibs-libdispatch | `0c24308` | `acer-manager/toolchain/swift-corelibs-libdispatch` (6,4M) |
| https://github.com/tpoechtrager/apple-libtapi | `2a57054` | `acer-manager/toolchain/apple-libtapi` (532M) |
| https://github.com/tpoechtrager/cctools-port | `7c795a0` | `acer-manager/toolchain/cctools-port` (79M) |

Mudanças locais: `cctools-port` usa o `lto.h`, o `Visibility.h` e o `llvm/Config/llvm-config.h` do LLVM
instalado no sistema ([patches/cctools-port-local.patch](patches/cctools-port-local.patch) tem o `lto.h`; os outros dois
são copiados de `/usr/include`). O `swift-corelibs-libdispatch` só tem a pasta `build/` local.

## Pacotes e binários

| Arquivo na pasta de trabalho | Origem | Por que fica fora |
|---|---|---|
| `wifi/v2.4.7/AirportMtkWlan-Sequoia-WiFi-v2.4.7.zip`, `wifi/v2.4.7/pacote/AirportMtkWlan.kext`, `wifi/backup/estavel-2.4.7/AirportMtkWlan-2.4.7.kext` | https://github.com/Arxusion/AirportMtkWlan (release 2.4.7, só Wi-Fi) | binário de terceiros; o `tools/macos-postinstall.sh` baixa |
| `wifi/backup/AirportMtkWlan-1.5.0-nmx.kext` | https://github.com/kitsuneislife/nmx-intel (1.5.0) | binário de terceiros |
| `airdrop/pkg-leitura/AirportMtkBt-v2.4.7.zip` e os kexts extraídos | https://github.com/Arxusion/AirportMtkWlan (pacote Bluetooth 2.4.7) | binário de terceiros |
| `airdrop/build-24H326/AirportMtkBtPatcher.kext` | compilado de `airdrop/src` com `docs/notas/airdrop/patches/` | derivado de código de terceiros |
| `mic/sof/sof-bin-2026.09.2.tar.gz`, `sof-adl.ri`, `sof-rpl.ri` | https://github.com/thesofproject/sof-bin (v2026.09.2) | firmware da Intel |
| `wifi/*.kc`, `wifi/backup/*.kc`, `mic/AuxKC-antes-do-LatSOF.kc` | backups da AuxKC do macOS (`/Library/KernelCollections`) | contêm kexts da Apple |
| `rtx/Geekbench 7` | https://www.geekbench.com | binário comercial |
| `(mac) cpu/vsmc-1.3.8/`, `(mac) cpu/opencore-1.0.8/` | releases do VirtualSMC 1.3.8 e do OpenCore 1.0.8 (`tools/sources.tsv`) | o `tools/build.sh` baixa |
| tabelas ACPI em `.aml` (`acer-manager/acpi/*.aml`) | `acpidump` deste notebook | o `.dsl` entra em `docs/notas/acer-manager/acpi/` |

## Fora por conter dados da máquina

`smbios.json`, `cpu/smcread-s.txt` (ROM), `wifi/mtklog-*.txt` (SSID e MAC), logs `opencore-*.txt`, o PlatformInfo real
das EFIs e os arquivos do 1401 (AMFIPass, NullMothSafe.efi). Em `docs/notas/wifi/PARTE4.md` o nome da rede virou
`<removido>`; nas notas do SSD, os PARTUUIDs.
