# OpenCore no SSD, sem o pendrive (CachyOS, 2026-12-23)

Diagnóstico anterior, feito no macOS: `opencore-ssd/RESULTADO.md` (2026-12-21).

## Situação: levantamento feito, nada gravado
Nada foi gravado em partição nem na NVRAM. O pendrive foi montado só para leitura (`udisksctl mount -o ro`) e
desmontado depois.

### Discos [medido, `lsblk`]
| Disco | Partições | Sistema |
| --- | --- | --- |
| `nvme0n1` (476,9 GB) | `p1` EFI, FAT32, label `F`, 4 GiB, PARTUUID `<removido>`, montada em `/boot` (3,7 GiB livres, 328 MiB usados); `p2` btrfs (raiz do CachyOS) | CachyOS |
| `nvme1n1` (238,5 GB) | `p1` Microsoft Reserved, 16 MiB; `p2` APFS | macOS, **sem partição EFI** |
| `sda` (28,9 GB) | `p1` EFI, FAT32, label `OPENCORE`, PARTUUID `<removido>` | pendrive do OpenCore |

- O `/boot` só pode ser lido com root. O conteúdo descrito no `RESULTADO.md` (`EFI/BOOT` = Limine, `EFI/limine`,
  `EFI/Microsoft`, kernels na raiz) foi medido no macOS. Para conferir daqui (só leitura):
  `sudo ls -la /boot /boot/EFI /boot/EFI/BOOT /boot/EFI/limine`.

### Entradas de boot [medido, `efibootmgr -v`]
- `BootOrder: 0002,0001,2001,2002,2003`, `BootCurrent: 0002`.
- `Boot0002* Linux`: `\EFI\limine\limine_x64.efi` em `nvme0n1p1` (o Limine do CachyOS).
- `Boot0001* Windows Boot Manager`: `\EFI\Microsoft\Boot\bootmgfw.efi` em `nvme0n1p1`. É uma sobra: o Windows foi
  removido. Não mexi.
- `Boot2001/2002/2003`: USB, DVD e rede do firmware.

### Pendrive [medido]
- `EFI/OC` é idêntica à `EFI-pendrive-gui-2026-12-22` (`diff -rq` sem diferenças).
- `OpenCore.efi` `11ba0b76…`, `config.plist` `13f8bcf2…`, kext `SMCAcerNitro` `48aebc33…`.
- `EFI/BOOT/BOOTx64.efi` (`7b26e33b…`) é só o lançador do caminho de reserva da UEFI. Não é necessário no SSD, porque
  a entrada nova inicia o `\EFI\OC\OpenCore.efi` direto.
- Na raiz, 70 logs `opencore-*.txt`.

## Recomendação: opção a (`/EFI/OC` em `nvme0n1p1`)
- Única partição EFI interna, com 3,7 GiB livres para 14 MB.
- Não toca em `EFI/BOOT`, `EFI/limine`, `EFI/Microsoft` nem nos arquivos do Limine na raiz. O caminho de reserva da
  UEFI continua sendo o Limine.
- **Riscos:**
  - a partição é compartilhada com o CachyOS. Um erro de cópia na pasta errada pode afetar o boot do Linux (mitigado
    pelo backup em tar e por gravar só em `/boot/EFI/OC`, que não existe hoje);
  - `/boot` é o ponto de montagem do CachyOS; atualizações do Limine não usam `EFI/OC`, então não devem apagar a pasta
    [inferido].

**Opção b (partição EFI própria no SSD do macOS): não recomendo.**
- Exigiria encolher o APFS (só seguro pelo `diskutil` no macOS) e criar uma partição nova.
- A Microsoft Reserved de 16 MiB não serve: a `EFI/OC` tem 14 MB, sem folga, e FAT32 pede pelo menos ~33 MB.
- **Risco:** perda de dados no macOS se o redimensionamento falhar. Só faz sentido se você quiser o macOS
  independente do SSD do CachyOS.

## config.plist da cópia `~/Documentos/EFI-ssd-2026-12-23`
Cópia da `EFI-pendrive-gui-2026-12-22`. A gui e a pscale não foram alteradas. `ocvalidate` 1.0.8: sem problemas
(a gui também).

| Chave | Pendrive | SSD | Motivo |
| --- | --- | --- | --- |
| `Misc/Debug/Target` | 67 | **3** | 67 grava um `opencore-*.txt` de 256 KB na raiz da partição EFI a cada boot (são 70 no pendrive). No SSD eles se acumulariam ao lado do Limine. 3 mantém o log na tela, sem arquivo |
| `UEFI/Drivers/ResetNvramEntry.efi` Arguments | vazio | **`--preserve-boot`** | Sem isso, o "Reset NVRAM" do seletor apaga as entradas de boot da UEFI, inclusive a "OpenCore" e a "Linux" (docs 1.0.8, §11.9.1). O CachyOS ainda ligaria pelo `EFI/BOOT`, mas o OpenCore ficaria sem entrada |
| `Misc/Boot/LauncherOption` | Disabled | Disabled | `Full` ou `Short` fariam o OpenCore criar a própria entrada e se pôr em primeiro na ordem de boot. Como você quer escolher pelo F12 e não mudar a ordem, a entrada é criada à mão |
| `Misc/Security/ScanPolicy` | 0 | 0 | O seletor já enxerga tudo, inclusive o Limine |
| `Misc/BlessOverride` | `\EFI\limine\limine_x64.efi` | igual | Mostra o Limine (e por ele o CachyOS) no seletor. Continua válido no SSD, porque o Limine está na mesma partição |
| OpenLinuxBoot | ausente | ausente | Não precisa: o Limine já aparece pelo BlessOverride. O OpenLinuxBoot listaria os kernels sem passar pelo Limine e pediria driver e configuração novos |
| `Misc/Boot/Timeout` | 5 | 5 | Sem mudança |
| `UEFI/Quirks/RequestBootVarRouting` | true | true | O macOS não mexe na ordem de boot da UEFI |
| `PlatformInfo` | real | **idêntico** | Conferido por comparação no script, sem imprimir os valores |

- Hash do `config.plist` do SSD: `6886317373c43379f0e628341355beb3232b49b3bc3d8ae6b0562f4a5a4b8ded`.
- A `EFI-ssd-2026-12-23` tem o PlatformInfo real: **não copiar para o fork**.
- Ferramentas que procuram `EFI/OC` (`~/nmx-intel/tools/hybrid/efi.sh`, app 1401) vão achar a pasta no SSD. O app 1401
  pode estar apontando para o pendrive [inferido]: conferir depois do primeiro boot pelo SSD.

## Depois do seu ok (comandos propostos, ainda não rodados)
Você roda cada um. `nvme0n1p1` está montada em `/boot`.

**6. Backup da partição EFI inteira**
```bash
sudo tar -C /boot -cpf ~/Documentos/ESP-interna-antes-opencore-2026-12-23.tar .
sudo chown "$USER": ~/Documentos/ESP-interna-antes-opencore-2026-12-23.tar
tar -tf ~/Documentos/ESP-interna-antes-opencore-2026-12-23.tar > ~/Documentos/ESP-interna-antes-opencore-2026-12-23.lista.txt
```

**7. Copiar a EFI para `/boot/EFI/OC`** (o primeiro comando para se a pasta já existir)
```bash
sudo test ! -e /boot/EFI/OC && sudo cp -r ~/Documentos/EFI-ssd-2026-12-23/EFI/OC /boot/EFI/OC
```
Conferência (sem sudo de escrita):
```bash
cd ~/Documentos/EFI-ssd-2026-12-23/EFI/OC && find . -type f -exec sha256sum {} + | sort -k2 > /tmp/oc-origem.txt
sudo sh -c 'cd /boot/EFI/OC && find . -type f -exec sha256sum {} + | sort -k2' > /tmp/oc-ssd.txt
diff /tmp/oc-origem.txt /tmp/oc-ssd.txt && echo IGUAIS
```
O `/boot/EFI/BOOT/BOOTX64.EFI` (Limine) não é tocado.

**8. Entrada "OpenCore" na NVRAM**, com `--create-only`, para **não** entrar no `BootOrder`:
```bash
sudo efibootmgr --create-only --disk /dev/nvme0n1 --part 1 --label "OpenCore" --loader '\EFI\OC\OpenCore.efi'
efibootmgr -v
```
A ordem continua `0002,0001,…`. No teste, escolher "OpenCore" no F12.

**9.** O pendrive fica como está.

## Teste
F12 → "OpenCore" → macOS. Conferir `sysctl kern.acernitro.log`, o Wi-Fi, o Bluetooth e o microfone. Depois, reiniciar
normal e ver se o CachyOS liga pelo Limine. Pelo seletor do OpenCore, o Limine também deve aparecer.

## Como voltar
1. Remover a entrada (a entrada criada foi a Boot0000):
   `sudo efibootmgr --bootnum 0000 --delete-bootnum`
2. Remover só a pasta do OpenCore: `sudo rm -r /boot/EFI/OC`
3. Se algo além disso mudou na partição EFI, restaurar o backup:
   `sudo tar -C /boot -xpf ~/Documentos/ESP-interna-antes-opencore-2026-12-23.tar`
4. Sem boot nenhum: o pendrive OPENCORE continua funcionando pelo F12 ("EFI USB Device"), e o CachyOS liga pelo
   `EFI/BOOT/BOOTX64.EFI` (Limine) mesmo sem entradas na NVRAM.

## Gravado (2026-12-23)
- Backup: `~/Documentos/ESP-interna-antes-opencore-2026-12-23.tar` (343 MB, 341 itens, sem EFI/OC).
- `/boot/EFI/OC` copiada; 82 arquivos conferidos com `~/Documentos/oc-ref.sha`: HASHES_OK.
- Entrada `Boot0000* OpenCore` → `\EFI\OC\OpenCore.efi`. BootOrder inalterada: 0002,0001,2001,2002,2003.
- Pendente: teste pelo F12 (macOS sem pendrive) e conferir que o CachyOS ainda liga pelo Limine.

## Depois do teste (2026-12-23 a 2026-12-28)
- A entrada criada com `--create-only` não apareceu no F12 do Insyde: esse menu só lista entradas que estão no
  `BootOrder`. `sudo efibootmgr --bootnext 0000` liga o OpenCore uma vez; para ele aparecer no F12 sem tirar o Limine
  do primeiro lugar, ponha a entrada no fim: `sudo efibootmgr --bootorder 0002,0001,2001,2002,2003,0000`.
- O macOS liga pelo SSD sem o pendrive; o CachyOS continua ligando pelo Limine.
- A EFI do SSD agora sai do repositório: `tools/build.sh --stage installed --ssd --smbios … --nullmoth …` (Target 0, sem log, e
  `--preserve-boot`). Para trocar só o kext: copiar `SMCAcerNitro.kext/Contents/MacOS/SMCAcerNitro` para
  `/boot/EFI/OC/Kexts/…` com sudo e conferir o sha256.
- Menu do OpenCore demorando ~30 s: era o log. Nos logs do pendrive (Target 67) o OpenCore escreve 514 linhas antes do
  menu, a 72–214 ms cada (37 a 110 s). No SSD, com `Target` 0 (sem log), o menu aparece sem a espera. Para
  diagnosticar um travamento, voltar a 67 no pendrive, que é onde o log em arquivo faz sentido.
