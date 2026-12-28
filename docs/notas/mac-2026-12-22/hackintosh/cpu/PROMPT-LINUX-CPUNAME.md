# Pedido para o Claude Code no CachyOS: ligar o cpuname do RestrictEvents (pendrive do OpenCore)

Contexto: Hackintosh Acer Nitro ANV15-51 com OpenCore 1.0.8 no pendrive (partição FAT32 com rótulo `OPENCORE`,
PARTUUID `<removido>`). O objetivo é mudar **um único trecho** dos boot-args do
`EFI/OC/config.plist`, de `revpatch=sbvmm` para `revpatch=sbvmm,cpuname`. Nada mais muda.

## Regras
- Você não usa sudo. Me passa um comando por vez, explica o que faz, eu rodo e mando a saída.
- Não usa `|` nos comandos que eu digito: grava num arquivo e depois usa `grep`, `tail` ou `sed -n`.
- Não toca na partição EFI interna do SSD. Só no pendrive.
- **Não grava no pendrive sem o meu ok**, depois de me mostrar o diff e o resultado do ocvalidate.

## Passos
1. **Identificar** o pendrive pelo PARTUUID acima (`lsblk -o NAME,SIZE,FSTYPE,LABEL,PARTUUID,MOUNTPOINTS`) e dizer onde
   está montado. Se o PARTUUID não bater, pare.
2. **Backup:** copiar `EFI/OC/config.plist` para
   `~/Documentos/EFI-pendrive-antes-cpuname-2026-12-21/config.plist`, preservando a data (`cp -p`), e conferir que o
   sha256 é igual ao do original. Referência do macOS (2026-12-21, 20:30):
   `2c961d18c52a9b412792ee5700cdb2fda3bc11b90023a71f13325f86e0655b8c`. Se for diferente, diga, mas siga com o
   arquivo atual.
3. **Cópia de trabalho:** `~/Documentos/cpuname-2026-12-21/config.plist`. Nela, troque **só** `revpatch=sbvmm` por
   `revpatch=sbvmm,cpuname`, dentro de `NVRAM > Add > 7C436110-AB2A-4BBB-A880-FE41995C9F82 > boot-args`. Confira
   antes que o trecho aparece **uma única vez** no arquivo (`grep -c`). Se não aparecer uma vez exatamente, pare.
   Pode fazer a troca com `sed` ou com Python (`plistlib`), desde que preserve o resto do arquivo.
4. **Validar** com o ocvalidate **1.0.8** (é o binário `Utilities/ocvalidate/ocvalidate.linux` do
   `OpenCore-1.0.8-RELEASE.zip` oficial; sha256 do zip:
   `2011e8b7216ecb2645d97ea710df965947edd406846e92050b9bc4190be6d27b`). Rode na cópia de trabalho e também no
   original, e me mostre os dois resultados. A cópia não pode ter nenhum erro a mais que o original.
5. **Diff:** `diff -u` entre o backup e a cópia de trabalho. A única diferença esperada é a linha dos boot-args, que
   ganha `,cpuname`. Mostre o diff inteiro.
6. **Pare e espere o meu ok.**
7. Depois do ok: copie a cópia de trabalho para `EFI/OC/config.plist` do pendrive, rode `sync`, confira que o sha256
   do arquivo no pendrive é igual ao da cópia de trabalho, rode o ocvalidate no arquivo do pendrive e desmonte o pendrive
   (`umount`, confirmando que desmontou).

## Para saber (não é tarefa sua)
- O `revcpu=1` e o `revcpuname="Intel Core i5-13420H"` já estão na NVRAM do Mac. Não precisa adicionar nada além do
  `cpuname`.
- Se Ajustes do Sistema ou o `system_profiler` do macOS começarem a fechar sozinhos, desfazer é voltar o backup do
  passo 2 para o pendrive.

## Relatório final
Dispositivo e PARTUUID do pendrive, os sha256 (original, backup, cópia, gravado), o resultado dos dois ocvalidate,
o diff inteiro e a confirmação de que desmontou.
