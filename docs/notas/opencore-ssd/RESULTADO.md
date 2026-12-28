# OpenCore no SSD, sem o pendrive: diagnóstico (2026-12-21, 20:20)

Nada foi gravado. As duas partições EFI foram montadas só para leitura (`diskutil mount readOnly`).

## Discos [medido, `diskutil list` no macOS]
| Disco | Tamanho | Partições | Sistema |
| --- | --- | --- | --- |
| disk0 (interno) | 512 GB | `disk0s1` EFI "F", FAT32, 4,3 GB (partição `<removido>`); `disk0s2` Linux, 507,8 GB | CachyOS |
| disk1 (interno) | 256 GB | `disk1s1` Microsoft Reserved, 16,8 MB (sobra do Windows); `disk1s2` APFS, 256 GB | macOS |
| disk3 (pendrive) | 31 GB | `disk3s1` EFI "OPENCORE", FAT32 (partição `<removido>`) | OpenCore |

- **Uma só partição EFI interna**, a `disk0s1`. O SSD do macOS não tem partição EFI própria.
- Não há partição do Windows (removido pelo usuário). Sobraram a Microsoft Reserved e `EFI/Microsoft`.

## Partição EFI interna (`disk0s1`) [medido]
- 4,0 GiB, **284 MiB usados, 3,7 GiB livres**.
- `EFI/BOOT/BOOTX64.EFI` (400 KB): é o **Limine** (caminho de reserva da UEFI).
- `EFI/limine/limine_x64.efi` (800 KB).
- `EFI/Microsoft` (32 MB): `Boot` com `bootmgfw.efi` e BCD, e `Recovery`.
- Na raiz: `limine.conf`, `limine.conf.old`, `limine-splash.png`, `intel-ucode.img`, `loader/` e
  `fb09bd9080aa4e4e87fc85131c87f72d/` com os kernels do CachyOS (`linux-cachyos`, `linux-cachyos-lts` e snapshots).
  **O CachyOS inicia por esta partição.**
- Menu do Limine: "CachyOS" e, em "Other systems and bootloaders", "EFI fallback", que carrega
  `EFI/Microsoft/Boot/bootmgfw.efi` (sem Windows, não leva a nada).
- Marcas de um macOS que já montou com escrita: `.Spotlight-V100` e `.fseventsd` (de 2026-12-21, 06:00). Inofensivas.

## Pendrive (`disk3s1`) [medido]
- `EFI/OC`: **16 MB** (79 arquivos): ACPI 80K, Drivers 192K (OpenHfsPlus, OpenRuntime, ResetNvramEntry), Kexts 14M
  (23 kexts), Resources 16K, Tools 1,3M, `OpenCore.efi` (build DEBUG), `config.plist` e
  `config.plist.before-1401-20261221-060349`.
- `EFI/BOOT` 80K. Na raiz há também `com.apple.recovery.boot`, `WhateverXe-Graphics-0.4.6.pkg`, notas e **44 logs
  `opencore-*.txt` de 256 KB**.

## Opções do config.plist que importam para a mudança
| Chave | Valor | Efeito no SSD |
| --- | --- | --- |
| `Misc/Boot/LauncherOption` | Disabled | O OpenCore **não** cria a entrada de boot sozinho; ela tem de ser criada pelo `efibootmgr` no CachyOS |
| `Misc/Debug/Target` | 67 (ligado, na tela e **em arquivo**) | Cada boot grava um `opencore-*.txt` de 256 KB na raiz da partição EFI. No SSD eles iriam se acumular ao lado do Limine. Sugestão: passar para 3 (sem arquivo) ou limpar de tempos em tempos |
| `Misc/Security/ScanPolicy` | 0 | O seletor mostra tudo, inclusive o Limine/CachyOS |
| `UEFI/Quirks/RequestBootVarRouting` | true | O macOS não altera a ordem de boot da UEFI |
| `Misc/Boot/ShowPicker`, `Timeout` | true, 5 s | iguais |
| `Misc/Tools` | UEFI Shell, "1401: Remove NVIDIA driver", "1401: Start once without NVIDIA driver" | saídas de emergência continuam disponíveis |

- O app 1401 altera o `config.plist` (há um `config.plist.before-1401-…`). Depois da mudança ele precisa apontar para a
  partição EFI do SSD, senão continua mexendo no pendrive [inferido].

## Entradas de boot da UEFI
O macOS não mostra as `Boot####`. **Falta o `efibootmgr -v` no CachyOS.**

## Recomendação
Colocar o OpenCore em **`disk0s1`, como `EFI/OC`**, ao lado de `EFI/BOOT`, `EFI/limine` e `EFI/Microsoft`, sem tocar
nessas pastas nem nos arquivos do Limine:
- é a única partição EFI interna e tem 3,7 GiB livres para 16 MB;
- `EFI/BOOT/BOOTX64.EFI` continua sendo o Limine, então o caminho de reserva do CachyOS não muda;
- o OpenCore entra por uma entrada de boot própria (`\EFI\OC\OpenCore.efi` em `disk0s1`), criada com o `efibootmgr` e
  posta em primeiro lugar. O Limine fica como segunda entrada e também aparece no seletor do OpenCore;
- o pendrive continua como reserva.

## Decisão do usuário: pasta própria, não `EFI/OC` (2026-12-21, 20:25)
- O OpenCore aceita outra pasta [lido na documentação, `Docs/Configuration.tex`, seção Directory Structure]: "The
  directory OpenCore.efi resides in is called the root directory, which is set to EFI\OC by default. When launching
  OpenCore.efi directly or through a custom launcher however, other directories containing OpenCore.efi files are also
  supported." A entrada criada pelo `efibootmgr` inicia o `OpenCore.efi` diretamente, que é o caso coberto.
- O `config.plist` do pendrive não tem caminho fixo `EFI\OC`. As Tools usam caminhos relativos (`OpenShell.efi`,
  `NullMothSafe.efi`, `RealPath = false`) [medido].
- Nome proposto: `EFI/OpenCore` (cópia de `EFI/OC` do pendrive), com a entrada `\EFI\OpenCore\OpenCore.efi`.
- Ferramentas de fora que assumem `EFI/OC` não vão achar essa pasta: `~/nmx-intel/tools/hybrid/efi.sh` (linha 51,
  `OC=$ESP/EFI/OC`) e provavelmente o app 1401 [inferido]. Mudanças na EFI do SSD terão de ser feitas à mão ou com
  essas ferramentas ajustadas.
- Os logs `opencore-*.txt` (Target 67) continuam indo para a raiz da partição EFI, não para a pasta.

## Revisão (2026-12-21, 20:27): volta para `EFI/OC`
Por causa das ferramentas que procuram `EFI/OC` (`efi.sh`, app 1401), o usuário desistiu da pasta própria. O plano volta
a ser `disk0s1:/EFI/OC`, com a entrada `\EFI\OC\OpenCore.efi`. A pasta `EFI/OC` não existe hoje na partição interna,
então não há nada para sobrescrever.

## Pedido para o CachyOS (2026-12-21, 20:30)
- `PROMPT-LINUX.md` (Parte 2: identificação, `efibootmgr -v`, imagem `dd` e cópia dos arquivos da partição EFI interna,
  cópia do pendrive). SHA-256 `3820a1a738ed2835aa0d4740fd9117fc2c006a709dbf9125957561812e51dbcc`.
- Copiado para a raiz do pendrive como `PROMPT-LINUX-OPENCORE-SSD.md` (hash igual). O `PROMPT-LINUX.md` antigo do Wi-Fi
  ficou intacto.
- Referência para conferir a cópia no Linux e a instalação: `EFI/OC/OpenCore.efi`
  `11ba0b763d765fb82187214d1fa2ee5a9330f851461c12e34d532b7b91097875`, `EFI/OC/config.plist`
  `2c961d18c52a9b412792ee5700cdb2fda3bc11b90023a71f13325f86e0655b8c`.
