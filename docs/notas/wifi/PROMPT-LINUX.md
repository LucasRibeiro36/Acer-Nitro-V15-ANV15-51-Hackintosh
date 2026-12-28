# Pedido para o Claude Code no Linux: boot-args do Wi-Fi na EFI do pendrive

## Contexto
Hackintosh Acer Nitro ANV15-51, macOS Sequoia 15.8.4. O OpenCore **1.0.8 DEBUG** (`DBG-108-2026-09-27`) roda de um
**pendrive USB**, não do disco interno. No macOS vou trocar o driver de Wi-Fi (MediaTek MT7921) pela versão
AirportMtkWlan v2.4.7. Ao iniciar, essa versão reseta o Bluetooth da placa, e o meu Bluetooth hoje funciona.
Dois boot-args desligam esses resets e precisam estar na EFI **antes** do primeiro boot com o driver novo:

- `-mtknobtsubsysreset`: desliga o reset do subsistema BT feito logo depois que o Wi-Fi inicia.
- `-mtkbtportresetoff`: desliga a rotina atrasada (15 s, até 4 tentativas) que reseta o BT e a porta USB.

Também quero uma segunda cópia da EFI, só em disco, com `-mtkwlanoff` (deixa o driver de Wi-Fi fora da placa),
para usar como plano B se o Wi-Fi novo der problema.

## Regras
- **Não use sudo por conta própria.** Me passe um comando por vez, explique o que ele faz, eu rodo e te mando a saída.
- Antes de montar ou gravar qualquer coisa, **identifique o pendrive com certeza** (`lsblk -o NAME,SIZE,TYPE,FSTYPE,LABEL,PARTLABEL,MODEL,TRAN,MOUNTPOINTS`)
  e me mostre por que aquela partição é a ESP do pendrive (TRAN=usb, FAT32, contém `EFI/OC/OpenCore.efi`). Não toque
  em nenhum disco interno (nvme/sata). Se houver dúvida, pare e pergunte.
- No pendrive, a **única** mudança permitida é a string `boot-args` em
  `NVRAM → Add → 7C436110-AB2A-4BBB-A880-FE41995C9F82` do `EFI/OC/config.plist`. Nada de kexts, drivers, ACPI,
  outras chaves, `OpenCore.efi` ou outros arquivos.
- Edite o plist com uma ferramenta que entenda plist (por exemplo `python3 -I` com `plistlib`), nunca com sed.
  Preserve a ordem e o conteúdo de todos os outros boot-args.
- A cópia com `-mtkwlanoff` **não** vai para o pendrive.

## Boot-args atuais (lidos no macOS em execução)
```
keepsyms=1 debug=0x100 alcid=11 -vi2c-force-polling revpatch=sbvmm -nvkmsnosmooth amfi_get_out_of_my_way=0x1 amfi=0x80 ipc_control_port_options=0 -nmintelfboff -allow3d -disablegfxfirmware nvfb=1 nvaccel=1 nvfbheads=4 latsof_auto=0
```
Se o `config.plist` do pendrive tiver um valor **diferente** deste, **pare e me mostre os dois** antes de editar.
Se algum dos dois boot-args novos já estiver presente, não duplique.

## Passos
1. **Identificar e montar** a ESP do pendrive (só leitura primeiro, se possível) e mostrar `EFI/OC/` e o
   `sha256sum` de `EFI/OC/config.plist`.
2. **Backup da EFI atual** em `~/Documentos/EFI-pendrive-antes-wifi-2026-12-21/` (cópia completa da pasta `EFI`,
   com `cp -a` ou `rsync -a`). Conferir com `diff -r` (sem diferenças) e com um manifesto
   `find … -type f -exec sha256sum {} +` do pendrive e da cópia, ordenado e comparado. Salvar o manifesto como
   `MANIFESTO-SHA256.txt` dentro da pasta do backup.
3. **Preparar a versão nova num diretório de trabalho**, sem tocar no pendrive ainda:
   copiar o backup para `~/Documentos/EFI-pendrive-wifi-2026-12-21/` e, ali, acrescentar no **final** da string
   `boot-args`: ` -mtknobtsubsysreset -mtkbtportresetoff`.
   Resultado esperado (se o valor atual for o de cima):
   ```
   keepsyms=1 debug=0x100 alcid=11 -vi2c-force-polling revpatch=sbvmm -nvkmsnosmooth amfi_get_out_of_my_way=0x1 amfi=0x80 ipc_control_port_options=0 -nmintelfboff -allow3d -disablegfxfirmware nvfb=1 nvaccel=1 nvfbheads=4 latsof_auto=0 -mtknobtsubsysreset -mtkbtportresetoff
   ```
   Provar que só isso mudou: carregar os dois plists com `plistlib` e comparar recursivamente; a única diferença deve
   ser essa chave. Mostrar também um `diff -u` do XML.
   Conferir também se `NVRAM → Delete → 7C436110-AB2A-4BBB-A880-FE41995C9F82` contém `boot-args`. Se **não**
   contiver, o OpenCore pode não aplicar a mudança: me avise e não altere o Delete sem meu ok.
4. **Criar `~/Documentos/EFI-pendrive-wifi-desligado-2026-12-21/`**: cópia de `EFI-pendrive-wifi-2026-12-21` com
   ` -mtkwlanoff` acrescentado no final do `boot-args` (os dois novos continuam). Mesma prova de diferença única
   (em relação à versão nova). **Não gravar no pendrive.**
5. **Validar com o ocvalidate da mesma versão do OpenCore (1.0.8)**. Use o `ocvalidate` do pacote OpenCorePkg 1.0.8
   (`Utilities/ocvalidate/ocvalidate.linux`). Se não houver um localmente, baixe o release 1.0.8 oficial de
   https://github.com/acidanthera/OpenCorePkg/releases para uma pasta nova e vazia, confira o hash se for publicado,
   e me diga de onde veio. Rodar nos três `config.plist`: backup, versão nova e versão com `-mtkwlanoff`. Os três
   precisam passar. Se o backup já der avisos, mostre-os; os novos não podem ter **nenhum aviso a mais** que o backup.
6. **Gravar no pendrive só depois do passo 5 passar e do meu ok**: copiar apenas o `config.plist` da versão nova
   por cima de `EFI/OC/config.plist` no pendrive, rodar `sync`, e conferir que o `sha256sum` do pendrive é igual ao do
   `config.plist` validado em `~/Documentos/EFI-pendrive-wifi-2026-12-21/`. Rodar o `ocvalidate` de novo no arquivo
   do pendrive. Conferir com `diff -r` que o resto da EFI do pendrive continua igual ao backup.
7. **Desmontar** com `sync` + `umount` (ou `udisksctl unmount -b …` e `udisksctl power-off -b …`) e confirmar que
   desmontou antes de eu tirar o pendrive.

## Relatório final
- Dispositivo e partição usados e como foram identificados.
- Os três diretórios em `~/Documentos` com o `sha256sum` de cada `config.plist`.
- O `boot-args` final do pendrive, inteiro.
- Saída do `ocvalidate` (versão e resultado) para os três arquivos e para o do pendrive.
- Se `boot-args` está no `NVRAM → Delete`.
- Confirmação de que só o `config.plist` mudou no pendrive.

Como voltar: copiar `~/Documentos/EFI-pendrive-antes-wifi-2026-12-21/EFI/OC/config.plist` de volta para o pendrive
(ou a pasta `EFI` inteira) e conferir o hash com o `MANIFESTO-SHA256.txt`. Para o plano B, copiar o `config.plist` de
`EFI-pendrive-wifi-desligado-2026-12-21`.
