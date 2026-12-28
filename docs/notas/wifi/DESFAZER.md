# DESFAZER: Wi-Fi MT7921 (AirportMtkWlan)

Atualizado em 2026-12-21, 18:20. **Base estável agora: AirportMtkWlan 2.4.7 (Arxusion, Sequoia, só Wi-Fi) com a AuxKC
atual.** Aprovada no teste da Parte 4: dois sleeps (um com DarkWake, outro de 27 min) com volta automática do Wi-Fi,
Bluetooth normal e velocidade igual ou melhor que a da 1.5.0.

## Hashes esperados (SHA-256 completos)

Base estável (2.4.7):
- **Kext 2.4.7** (binário `Contents/MacOS/AirportMtkWlan`, UUID 017DE19C-4C78-3BCD-8B57-20216EB7220A):
  `0da9ccff84a3600ceffb811ef3a9d721046634acffa44729e5289ed72d3d5398`
- **AuxKC estável** (13 kexts, UUID 67520EAE-98A6-4727-4287-3B9C6E50C440, gerada pelo kernelmanagerd às 17:12):
  `06b27512715986731c0bfe3cd2b441f7203586e2c49adbfb4815ae4a849290fe`

Base anterior (1.5.0 nmx, só para voltar atrás):
- **Kext 1.5.0**: `7c9546fba1228cd029d04732d5b2577aa42228799d19f5f4b486814d5547c278`
- **AuxKC antiga** (13 kexts, UUID 4ADB06A7-B270-4837-3BC5-D07413244303):
  `7a8315b28a599e581c69aa0e6fd34c09f57c5c5740b1061c2ba2dda445ccbdc1`

## Backups

| O quê | Caminho |
| --- | --- |
| Kext 2.4.7 (estável) | `~/hackintosh/wifi/backup/estavel-2.4.7/AirportMtkWlan-2.4.7.kext` |
| AuxKC estável | `~/hackintosh/wifi/backup/estavel-2.4.7/AuxKC-estavel-wifi-2.4.7.kc` |
| Kext 1.5.0 | `~/hackintosh/wifi/backup/AirportMtkWlan-1.5.0-nmx.kext` |
| AuxKC antiga (1.5.0) | `~/hackintosh/wifi/backup/AuxKC-antes-wifi-2.4.7.kc` |
| Pacote oficial 2.4.7 | `~/hackintosh/wifi/v2.4.7/AirportMtkWlan-Sequoia-WiFi-v2.4.7.zip` |

## Regras
- Nunca deixar dois AirportMtkWlan.kext em `/Library/Extensions`: sempre `rm -rf` antes de copiar.
- Nunca usar `cp` por cima da AuxKC em uso: copiar para um `.tmp` na mesma pasta, conferir o hash e trocar com `mv -f`.
- O `kernelmanagerd` pode refazer a AuxKC sozinho logo depois de mudanças em `/Library/Extensions`. Por isso o hash
  da AuxKC é conferido **no fim**. Se não bater, rode
  `kmutil inspect -a x86_64 -A /Library/KernelCollections/AuxiliaryKernelExtensions.kc` e confira se lista 13 kexts
  com a versão certa do AirportMtkWlan. Se listar, pode reiniciar.
- **EFI:** a 2.4.7 depende dos boot-args `-mtknobtsubsysreset -mtkbtportresetoff` (sem eles, ela reseta o
  Bluetooth Lite-On `04ca:3802`). **Não volte o `config.plist` de `EFI-pendrive-antes-wifi-2026-12-21` enquanto usar a
  2.4.7.** A EFI certa para a base estável é a de `~/Documentos/EFI-pendrive-wifi-2026-12-21` (no Linux).
- O `-nvoff` ("Start once without NVIDIA driver") **não** desliga o Wi-Fi na 2.4.7; só o `-mtkwlanoff` desliga.

Os blocos abaixo têm só comandos, sem comentários. Rode um por vez, na ordem.

---

## A. Voltar para a base estável 2.4.7, com o macOS funcionando
Use se algo mudar o kext ou a AuxKC no futuro (outra instalação, atualização) e o Wi-Fi quebrar.

1. Tirar o kext que estiver lá:
```sh
sudo rm -rf /Library/Extensions/AirportMtkWlan.kext
```
2. Devolver a 2.4.7 (o `ditto` preserva root:wheel):
```sh
sudo ditto ~/hackintosh/wifi/backup/estavel-2.4.7/AirportMtkWlan-2.4.7.kext /Library/Extensions/AirportMtkWlan.kext
```
3. Conferir. Esperado: o hash do kext 2.4.7 e uma única linha no `ls`.
```sh
shasum -a 256 /Library/Extensions/AirportMtkWlan.kext/Contents/MacOS/AirportMtkWlan
```
```sh
ls -d /Library/Extensions/AirportMtk*
```
4. AuxKC estável para um `.tmp`:
```sh
sudo cp -p ~/hackintosh/wifi/backup/estavel-2.4.7/AuxKC-estavel-wifi-2.4.7.kc /Library/KernelCollections/AuxKC-volta.tmp
```
5. Conferir. Esperado: as duas linhas com o hash da AuxKC estável.
```sh
shasum -a 256 ~/hackintosh/wifi/backup/estavel-2.4.7/AuxKC-estavel-wifi-2.4.7.kc /Library/KernelCollections/AuxKC-volta.tmp
```
6. Troca atômica:
```sh
sudo mv -f /Library/KernelCollections/AuxKC-volta.tmp /Library/KernelCollections/AuxiliaryKernelExtensions.kc
```
7. Conferir (esperado: o hash da AuxKC estável; veja a regra do kernelmanagerd) e reiniciar:
```sh
shasum -a 256 /Library/KernelCollections/AuxiliaryKernelExtensions.kc
```
```sh
sudo reboot
```
Depois do boot, `kmutil showloaded --list-only | grep -i AirportMtk` deve mostrar `2.4.7` com `017DE19C…`.

Atenção: a AuxKC estável contém os 13 kexts **de hoje** (NVIDIA 3.4.1, LatSOFAudio 1.1.29 etc.). Se algum outro kext de
`/Library/Extensions` mudar depois, não use a AuxKC estável: gere uma nova com `kmutil create` (como na Parte 3).

## B. Voltar para a 1.5.0, com o macOS funcionando
Só se a 2.4.7 começar a dar problema. A 1.5.0 não volta sozinha do sleep (contorno: Wi-Fi off/on).
Os mesmos 7 passos da parte A, trocando os caminhos:
- kext: `~/hackintosh/wifi/backup/AirportMtkWlan-1.5.0-nmx.kext` (esperado: hash do kext 1.5.0);
- AuxKC: `~/hackintosh/wifi/backup/AuxKC-antes-wifi-2.4.7.kc` (esperado: hash da AuxKC antiga).

1. Tirar o kext:
```sh
sudo rm -rf /Library/Extensions/AirportMtkWlan.kext
```
2. Devolver a 1.5.0:
```sh
sudo ditto ~/hackintosh/wifi/backup/AirportMtkWlan-1.5.0-nmx.kext /Library/Extensions/AirportMtkWlan.kext
```
3. Conferir (esperado: hash do kext 1.5.0):
```sh
shasum -a 256 /Library/Extensions/AirportMtkWlan.kext/Contents/MacOS/AirportMtkWlan
```
4. AuxKC antiga para um `.tmp`:
```sh
sudo cp -p ~/hackintosh/wifi/backup/AuxKC-antes-wifi-2.4.7.kc /Library/KernelCollections/AuxKC-volta.tmp
```
5. Conferir (esperado: hash da AuxKC antiga, nas duas linhas):
```sh
shasum -a 256 ~/hackintosh/wifi/backup/AuxKC-antes-wifi-2.4.7.kc /Library/KernelCollections/AuxKC-volta.tmp
```
6. Troca atômica:
```sh
sudo mv -f /Library/KernelCollections/AuxKC-volta.tmp /Library/KernelCollections/AuxiliaryKernelExtensions.kc
```
7. Conferir e reiniciar:
```sh
shasum -a 256 /Library/KernelCollections/AuxiliaryKernelExtensions.kc
```
```sh
sudo reboot
```
Os boot-args `-mtknobtsubsysreset -mtkbtportresetoff` podem ficar: a 1.5.0 ignora os dois.

## C. Se o macOS não chega à área de trabalho, mas o boot passa do OpenCore
No Linux, copie para o pendrive o `EFI/OC/config.plist` de `~/Documentos/EFI-pendrive-wifi-desligado-2026-12-21`.
Ele tem `-mtkwlanoff`, então o driver de Wi-Fi não toca na placa. Inicie o macOS e faça a parte **A** ou **B**.
Depois, no Linux, volte o `config.plist` de `~/Documentos/EFI-pendrive-wifi-2026-12-21`.

## D. Pelo Recovery, para a base estável 2.4.7 (OpenCore → macOS Recovery → Utilitários → Terminal)
Os comandos já rodam como root, sem sudo. O FileVault está desligado, então o volume de dados costuma montar sozinho
em `/Volumes/MacOS - Data`. As aspas são obrigatórias por causa dos espaços.

1. Conferir o volume de dados. Esperado: a lista de kexts.
```sh
ls "/Volumes/MacOS - Data/Library/Extensions"
```
Se der "No such file or directory", monte o volume e repita o `ls`:
```sh
diskutil mount "MacOS - Data"
```
2. Tirar o kext que estiver lá:
```sh
rm -rf "/Volumes/MacOS - Data/Library/Extensions/AirportMtkWlan.kext"
```
3. Devolver a 2.4.7:
```sh
ditto "/Volumes/MacOS - Data/Users/lucasr/hackintosh/wifi/backup/estavel-2.4.7/AirportMtkWlan-2.4.7.kext" "/Volumes/MacOS - Data/Library/Extensions/AirportMtkWlan.kext"
```
```sh
chown -R root:wheel "/Volumes/MacOS - Data/Library/Extensions/AirportMtkWlan.kext"
```
4. Conferir. Esperado: o hash do kext 2.4.7.
```sh
shasum -a 256 "/Volumes/MacOS - Data/Library/Extensions/AirportMtkWlan.kext/Contents/MacOS/AirportMtkWlan"
```
5. AuxKC estável para um `.tmp`:
```sh
cp -p "/Volumes/MacOS - Data/Users/lucasr/hackintosh/wifi/backup/estavel-2.4.7/AuxKC-estavel-wifi-2.4.7.kc" "/Volumes/MacOS - Data/Library/KernelCollections/AuxKC-volta.tmp"
```
6. Conferir. Esperado: o hash da AuxKC estável. Se for diferente, **pare**.
```sh
shasum -a 256 "/Volumes/MacOS - Data/Library/KernelCollections/AuxKC-volta.tmp"
```
7. Troca atômica:
```sh
mv -f "/Volumes/MacOS - Data/Library/KernelCollections/AuxKC-volta.tmp" "/Volumes/MacOS - Data/Library/KernelCollections/AuxiliaryKernelExtensions.kc"
```
8. Conferir (esperado: o hash da AuxKC estável) e reiniciar:
```sh
shasum -a 256 "/Volumes/MacOS - Data/Library/KernelCollections/AuxiliaryKernelExtensions.kc"
```
```sh
reboot
```
Para voltar à 1.5.0 pelo Recovery, use os mesmos passos com
`backup/AirportMtkWlan-1.5.0-nmx.kext` e `backup/AuxKC-antes-wifi-2.4.7.kc` (hashes da base anterior).

## E. EFI (no Linux)
- EFI da base estável: `~/Documentos/EFI-pendrive-wifi-2026-12-21` (boot-args com `-mtknobtsubsysreset -mtkbtportresetoff`).
- Emergência: `~/Documentos/EFI-pendrive-wifi-desligado-2026-12-21` (mais `-mtkwlanoff`).
- Original, só junto com a volta à 1.5.0: `~/Documentos/EFI-pendrive-antes-wifi-2026-12-21`.

## Referência de "tudo normal" na base estável
- `kmutil showloaded --list-only | grep -i AirportMtk` → `com.flxxxxddd.AirportMtkWlan (2.4.7) 017DE19C-4C78-3BCD-8B57-20216EB7220A`.
- `nvram boot-args` termina em `latsof_auto=0 -mtknobtsubsysreset -mtkbtportresetoff`.
- Wi-Fi: 802.11ax, 5 GHz ch 48, 80 MHz, link 1081–1201 Mbit/s, ~190–255 Mbit/s de download pelo `en1`.
  Volta sozinho do sleep. `MTKSysPMFailures` = 0 no ioreg.
- Nenhuma propriedade `MtkBtSubsysReset` / `MtkBtPortResetAttempts` no ioreg (resets de BT desligados).
- Bluetooth: State On, THIRD_PARTY_DONGLE, USB, versão reportada **v9478 c9493** (com a 1.5.0 era v9730 c9233).
