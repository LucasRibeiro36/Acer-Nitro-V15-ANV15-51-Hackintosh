# Pedido para o Claude Code no CachyOS: backup antes de pôr o OpenCore no SSD (Parte 2)

Contexto: Acer Nitro ANV15-51 com CachyOS (SSD de 512 GB) e macOS (SSD de 256 GB). O OpenCore hoje inicia por um pendrive
e vai passar para a partição EFI interna, como `EFI/OC`. Esta etapa é **só backup e leitura**. A instalação vem depois,
em outro pedido.

## Regras
- Você não usa sudo. Me passa um comando por vez, explica o que faz, eu rodo e mando a saída.
- **Não grava nada na partição EFI interna nem no pendrive.** Monte só para leitura o que não estiver montado.
- Não apaga nem sobrescreve `EFI/Microsoft`, `EFI/limine`, `EFI/BOOT` nem os arquivos do Limine na raiz.
- Não formata, não redimensiona e não cria partições.
- Não usa `|` nos comandos que eu digito: grava num arquivo e depois usa `grep`, `tail` ou `sed -n`.

## O que o macOS já mediu (2026-12-21) e o que conferir aqui
| Partição | PARTUUID (minúsculas no Linux) | FAT label | Conteúdo |
| --- | --- | --- | --- |
| EFI interna, SSD de 512 GB | `<removido>` | `F` | 4,0 GiB, 284 MiB usados; `EFI/BOOT` (Limine), `EFI/limine`, `EFI/Microsoft`; na raiz `limine.conf`, `intel-ucode.img`, `loader/`, `fb09bd9080aa4e4e87fc85131c87f72d/` (kernels) |
| Pendrive | `<removido>` | `OPENCORE` | `EFI/OC` (16 MB), `EFI/BOOT`, `com.apple.recovery.boot`, logs `opencore-*.txt` |

O SSD do macOS (256 GB) não tem partição EFI. O Windows foi removido.

## Passos
1. **Identificar.** `lsblk -o NAME,SIZE,TYPE,FSTYPE,LABEL,PARTUUID,MOUNTPOINTS > ~/lsblk.txt` e `blkid > ~/blkid.txt`
   (o `blkid` pode precisar de sudo para mostrar tudo). Confirme pelos dois PARTUUID acima qual é o dispositivo da
   partição EFI interna (provavelmente `/dev/nvme?n1p1`) e qual é o do pendrive. Diga onde a partição EFI interna está
   montada (no CachyOS com Limine, costuma ser `/boot`). **Se algum PARTUUID não bater, pare e me diga.**
2. **Pasta de backup:** `~/Documentos/ESP-interna-antes-opencore-2026-12-21`.
3. **Entradas de boot:** salvar `efibootmgr -v` em `efibootmgr-v.txt` dentro da pasta e me mostrar o conteúdo. Diga
   qual entrada inicia o Limine, qual é o `BootOrder` e se sobrou alguma entrada do Windows.
4. **Partição EFI interna, inteira, de dois jeitos:**
   - imagem bruta, lendo o dispositivo e gravando só em casa:
     `sudo dd if=/dev/<partição EFI interna> of=~/Documentos/ESP-interna-antes-opencore-2026-12-21/esp-interna.img bs=4M status=progress conv=fsync`,
     e depois `sha256sum` da imagem e do dispositivo, que precisam ser iguais;
   - arquivos: `cp -a` da partição montada para `.../arquivos/`, com um `MANIFESTO-SHA256.txt` (sha256 de cada arquivo)
     e `diff -r` entre a partição e a cópia, que precisa sair vazio.
5. **Pendrive inteiro**, em `~/Documentos/EFI-pendrive-antes-opencore-ssd-2026-12-21`: monte só para leitura, se
   preciso; faça `cp -a` de todo o conteúdo, o `MANIFESTO-SHA256.txt` e o `diff -r`. Confira à parte o sha256 de
   `EFI/OC/OpenCore.efi` e de `EFI/OC/config.plist`.
6. **Espaço:** confirme com `df -h` que a partição EFI interna tem pelo menos 1 GiB livre (o macOS viu 3,7 GiB) e
   informe o tamanho de `EFI/OC` no pendrive (`du -sh`; o macOS viu 16 MB).
7. **Desmontar** o pendrive (`sync` e `umount`) e confirmar que desmontou. A partição EFI interna fica montada como o
   sistema a deixa.

## Relatório final
- Dispositivo, PARTUUID e ponto de montagem da partição EFI interna e do pendrive.
- A saída inteira do `efibootmgr -v`.
- Tamanho e sha256 da `esp-interna.img`, iguais ao do dispositivo.
- Número de arquivos, `diff -r` vazio e os sha256 de `OpenCore.efi` e `config.plist`.
- Espaço livre na partição EFI interna.
- Confirmação de que nada foi gravado na partição EFI interna nem no pendrive.

Pare depois disso. A cópia de `EFI/OC` para a partição interna e a nova entrada no `efibootmgr` vêm em outro pedido.
