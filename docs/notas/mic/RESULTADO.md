# Microfone interno (DMIC) — LatSOF-Audio `acer/current` no Acer 1025:171E

Data: 21/12/2026 · Máquina: macOS 15.8.4 (24H326), x86_64

## Conteúdo desta pasta

| Pasta | Origem | Commit |
|---|---|---|
| `LatSOF-Audio-acer/` | github.com/Thatisjigen/LatSOF-Audio, branch `acer/current` (**candidato principal**) | `493bd2d` (o mesmo `tested_commit` do manifest do projeto Acer) |
| `acer-nitro-anv15-52-macos/` | github.com/Thatisjigen/acer-nitro-anv15-52-macos (onde está o link, em `postinstall/README.md`) | `e06be8c` |
| `GigabyteSSTMicrophone/` | plano B, sem alterações | `5c10763` |
| `RaptorLake_IntelDSP_Hackintosh/` | só README e imagem, sem código | `7aa8ec1` |
| `sof/` | firmware oficial baixado do sof-bin (veja a seção 3) | — |

Kext compilado: `~/hackintosh/mic/LatSOF-Audio-acer/kext/LatSOFAudio.kext`

## 6. HDEF pelo ioreg (sem sudo)

```
"vendor-id"           = <86800000>  -> 0x8086
"device-id"           = <ca510000>  -> 0x51CA
"subsystem-vendor-id" = <25100000>  -> 0x1025 (Acer)
"subsystem-id"        = <1e170000>  -> 0x171E
"pcidebug"            = "0:31:3"    -> 00:1f.3
"compatible"          = "pci1025,171e","pci8086,51ca",...
"layout-id"           = 7
```

Isso confirma **1025:171E**. Observação à parte: o `boot-args` tem `alcid=11`, mas o ioreg mostra `layout-id = 7`. Não afeta o LatSOF.

## 3. Respostas sobre o LatSOF-Audio `acer/current`

### 3.1 Aceita 8086:51CA com qualquer subsystem?

**Sim.** Em `LatSOFAudioDevice.cpp:1131-1133`, a função `start()` percorre os `IOPCIDevice` e aceita o primeiro que tiver vendor `0x8086` e device `0x02C8` (Comet Lake) ou `0x51CA`. Ela **não lê o subsystem** nem confere bus/device/function. O `Info.plist` casa com `IOResources`, então o kext carrega em qualquer máquina. Se não achar o controlador, para com `Status = "FAILED: cAVS not found"`. Com 0x51CA, ele usa `gHostCores = 0x1` (linha 1141), como o `tgl_chip_info` do Linux. **Não precisa de nenhuma alteração para o 1025:171E.**

### 3.2 Quantos microfones, qual PDM e onde se ajusta?

**2 microfones (A+B) no PDM0, em estéreo, a 48 kHz, S32.** Tudo isso está fixo no código, não em arquivo de configuração:

- `LatSOFAudioDevice.cpp:3686-3705`, mensagem DAI_CONFIG do DMIC (216 bytes):
  - linha 3694-3695: `pdmclk_min = 2400000`, `pdmclk_max = 4800000`
  - linha 3696: `fifo_fs = 48000`
  - linha 3698: `duty_min = 40`, `duty_max = 60`
  - linha 3699: `num_pdm_active = 1`
  - linha 3703: `id = 0, mic_a = 1, mic_b = 1`. **Para usar o PDM1, troque o primeiro `0` por `1`.**
  - linha 3704: o PDM1 foi removido ("this board has one PDM controller")
- `LatSOFAudioDevice.hpp:58` `kLatSOF_CapChannels 2` e `LatSOFKernelAudio.cpp:24` `kEngineChannels 2`: são os canais da captura e do engine de áudio.

Esses valores vieram da NHLT do Dell Latitude 3410 (upstream) e foram mantidos no Acer ANV15-52. **4 microfones exigiriam mudar código:** `num_pdm_active = 2`, um segundo bloco PDM em `m+124+N`, 4 canais nos dois defines e no `pcm.channels`. Comparado ao Gigabyte: lá o duty é 48-52% e o PDM vem de um JSON. Aqui é 40-60% e fica no código.

Ainda não temos a NHLT do 1025:171E. Para confirmar, rode no Linux: `sudo dmesg | grep "DMICs detected in NHLT"` (deve dar 2) e `nhlt-dmic-info`, do alsa-utils, para ver o PDM.

### 3.3 Qual firmware embute e o hash bate com o sof-bin oficial?

O kext embute `kext/LatSOFAudio/Firmware/sof-rpl.ri` (`sof_firmware_embed.s`, `.incbin`). O arquivo não vem no repositório (está no `.gitignore`); o `postinstall.py` (linhas 927-933) o tira do tarball de release. Conferi tudo manualmente:

| Item | SHA-256 |
|---|---|
| Release oficial `sof-bin-2026.09.2.tar.gz` (github.com/thesofproject/sof-bin/releases) | `5f7bc30b…f6b943e1` = o do manifest ✅ |
| `sof/intel-signed/sof-adl.ri` dentro do tarball (525056 bytes) | `294e5a51b1d3fc4ceda57780927c2a2ec95bb5d23477f879a9fb648c6c01cb30` = `member_sha256` do manifest ✅ |
| Mesmo arquivo no git do sof-bin, commit `fcd5ae8`, `v2.2.x/sof-v2.2/intel-signed/sof-adl.ri` | `294e5a51…` ✅ (o mesmo binário que o Gigabyte usa) |
| Seção `__DATA,__sof_fw` dentro do **kext compilado** | `294e5a51…` ✅ |

No tarball, `sof/intel-signed/sof-rpl.ri` é um **symlink para `sof-adl.ri`**. É firmware assinado pela Intel, SOF 2.2.0, **IPC3**, igual ao que o Linux carrega em `intel/sof/sof-rpl.ri`. O caminho `sof-ipc4/rpl/` (707036 bytes) é IPC4 e **não** serve para este kext.

### 3.4 Roda no Sequoia 15.8.4?

**Compila e linka, mas nunca foi testado com Raptor Lake no Sequoia.**

- **Build:** `DEPLOYMENT_TARGET = 14.0`, e o `Info.plist` pede `kpi.* 14.0`, `IOAudioFamily 200.5` e `IOPCIFamily 2.9`.
- **Símbolos:** `kmutil libraries -p LatSOFAudio.kext` resolveu os **558 símbolos** contra as coleções desta máquina (IOAudioFamily 600.2, kpi 24.6.0), sem nenhum faltando.
- **Onde foi testado:** o upstream (pokipoi) foi verificado no **Sequoia 15** com Comet Lake. O fork Acer foi testado só no ANV15-52 com **Tahoe 26.7.3 (25G342)**. Ninguém relata o Raptor Lake no Sequoia.
- **Pré-requisito de VT-d:** `ioreg -r -c AppleVTD` não mostra nada, então o mapeador VT-d não está ativo (é o que `DisableIoMapper = true` faz). O README exige isso, senão a DMA do DSP é descartada.

### 3.5 O que faz no sleep e no wake?

Registra-se no PM (`PMinit`/`registerPowerDriver`/`joinPMtree`, linhas 1342-1344) e recebe as mensagens do sistema pelo `sPowerInterestHandler` (linhas 4199-4225).

- **Antes do sleep** (`kIOMessageSystemWillSleep`): marca `gSleepImminent` e prepara a pausa do engine.
- **Sleep** (`setPowerState(0)`, linha 4069): chama `shutdownForSleepGated()` (linha 4049), que faz `fastMute()`, anota se estava gravando (`gWasCapturing`), põe `hwReady = false` e cancela qualquer retry pendente. Não faz um desligamento elaborado do DSP; a energia do controlador fica com o AppleHDA.
- **Wake** (`setPowerState(1)`, linha 4074): só age depois de um sleep real (`gSleptOnce`). Liga bus master e memória, zera o TCSEL e **refaz os mapeamentos de BAR0 e BAR4**. **Não** reinicia o DSP ali mesmo: põe `gWakeReinitPending = true`. Um timer de 500 ms (`jackPoll`) então tenta recarregar o firmware e a topologia, até **12 tentativas a cada ~1,5 s**, com verificações prévias, inclusive de que o AppleHDA não está usando o stream emprestado. Se havia uma sessão de captura aberta, ela é retomada depois.
- **Abertura e fechamento da tampa:** trata `kIOPMMessageClamshellStateChange`.
- **Se o remapeamento falhar:** grava `BAR-Remap = FAILED` e tenta de novo no próximo wake.
- **Propriedades para acompanhar no ioreg:** `Wake-Retry`, `BAR-Remap`, `Engine-Resume`, `Status`.

O projeto Acer afirma que funciona com sleep no Tahoe. No Sequoia, não foi testado.

### 3.6 Liga o DSP sozinho no boot? Tem boot-arg para desativar?

**Liga sozinho.** O modo automático (`gLabAuto = gLabAutoBoot = 1`, linhas 297-306) monta o perfil `LATSOF_PROD_LAB` (`enable=1 … hdaInit=0 prefwrun=1 pie=1 strictborrow=0 pciGate=1`). Cerca de 1,5-2 s depois do `start()`, o mecanismo de retry carrega o firmware fora da thread de matching e publica o microfone. O firmware é carregado por um stream de saída **emprestado** do controlador HDA (no ANV15-52, o SD8).

| Desliga | Como | Efeito |
|---|---|---|
| `-latsofoff` (boot-arg) | linha 1109 | `start()` retorna `false`: o kext não faz nada |
| `latsof_auto=0` (boot-arg) | linha 1203 | o kext carrega mas fica parado, sem tocar no hardware; dá para ligar depois com `sudo sysctl -w kern.latsof_lab="auto=1"` |
| `sudo sysctl -w kern.latsof_lab="auto=0"` | em tempo de execução | para o modo automático sem reiniciar |

⚠️ **O nome do boot-arg tem underline: `latsof_auto=0`.** O README do pokipoi e o do chxnathanaels escrevem `latsof-auto=0`, com hífen. Esta branch lê com `PE_parse_boot_argn("latsof_auto", …)`, então a forma com hífen **é ignorada**. O `-latsofoff` funciona como está escrito.

## 4. Compilação (feita; nada instalado, sem sudo)

```sh
cd ~/hackintosh/mic/LatSOF-Audio-acer/kext
cp ~/hackintosh/mic/sof/sof-bin-2026.09.2/sof/intel-signed/sof-adl.ri LatSOFAudio/Firmware/sof-rpl.ri
make
```

- **Ferramentas:** Command Line Tools, Apple clang 17.0.0.
- **Avisos:** 47, todos de APIs IOAudio obsoletas desde o 10.10. Nenhum erro.
- **Resultado:** `LatSOFAudio.kext/Contents/MacOS/LatSOFAudio`, Mach-O x86_64 kext, 673024 bytes.
  - SHA-256 `2fd0159601848d424fadb4a0d2812528e63a83069b85c09d621bf2d613ba781c`
  - Não é o mesmo do manifest (`afeba8ac…`); o UUID e o ambiente de build são diferentes. O firmware embutido é idêntico (seção 3.3).
- **Verificações:** `plutil -lint Info.plist` deu OK e o `kmutil libraries` resolveu tudo.
- **O que não foi feito:** o `postinstall.py` não foi executado, nada foi copiado para `/Library` e nada foi carregado.

## 5. Comandos de instalação (para você rodar; não foram executados)

Situação atual: a AuxKC (`/Library/KernelCollections/AuxiliaryKernelExtensions.kc`, de 21/12 11:40) contém **exatamente os 11 kexts** de `/Library/Extensions`. Então a reconstrução abaixo só acrescenta o LatSOF.

**Recomendo que o primeiro boot seja com o kext parado.** Antes de instalar, ponha `latsof_auto=0` nos `boot-args` do `config.plist` do OpenCore (seção NVRAM). Se o OpenCore não sobrescrever a NVRAM, `sudo nvram boot-args="… latsof_auto=0"` também serve.

```sh
# 0. Backup da AuxKC atual (é o que permite desfazer)
sudo cp -p /Library/KernelCollections/AuxiliaryKernelExtensions.kc \
  ~/hackintosh/mic/AuxKC-antes-do-LatSOF.kc

# 1. Copiar o kext
sudo cp -R ~/hackintosh/mic/LatSOF-Audio-acer/kext/LatSOFAudio.kext /Library/Extensions/
sudo chown -R root:wheel /Library/Extensions/LatSOFAudio.kext
# (sem chmod -R 755: o cp já deixa pastas e binário 755 e o Info.plist 644, que é o padrão)

# 2. Reconstruir a AuxKC num arquivo novo em ~/hackintosh/mic (mesmo comando do postinstall.py, passo auxkc, com --kernel)
sudo kmutil create -n aux --volume-root / --allow-missing-kdk \
  --kernel /System/Library/Kernels/kernel \
  -B /System/Library/KernelCollections/BootKernelExtensions.kc \
  -S /System/Library/KernelCollections/SystemKernelExtensions.kc \
  --repository /Library/Extensions \
  -A ~/hackintosh/mic/AuxKC-com-LatSOF.kc -z

# 3. Conferir: 12 kexts (os 11 de antes + com.hackintosh.LatSOFAudio)
kmutil inspect -a x86_64 -A ~/hackintosh/mic/AuxKC-com-LatSOF.kc | grep '/Library/Extensions/'

# 4. Só se o passo 3 estiver certo: trocar a AuxKC e reiniciar.
#    Nunca copiar por cima da AuxKC em uso (o kernel pode estar com ela mapeada):
#    copia para um .tmp no mesmo diretório e troca com mv, que é atômico.
sudo cp ~/hackintosh/mic/AuxKC-com-LatSOF.kc /Library/KernelCollections/AuxKC-nova.tmp
sudo chown root:wheel /Library/KernelCollections/AuxKC-nova.tmp && sudo chmod 644 /Library/KernelCollections/AuxKC-nova.tmp
shasum -a 256 ~/hackintosh/mic/AuxKC-com-LatSOF.kc /Library/KernelCollections/AuxKC-nova.tmp   # os dois iguais
sudo mv -f /Library/KernelCollections/AuxKC-nova.tmp /Library/KernelCollections/AuxiliaryKernelExtensions.kc
```

Depois de reiniciar, ainda com `latsof_auto=0`:

```sh
kmutil showloaded --list-only | grep -i latsof
ioreg -lw0 -r -c LatSOFAudioDevice | grep -E '"Status"|FW-Ready|IPC-Test|Topology'
sudo sysctl -w kern.latsof_lab="auto=1"      # liga o DSP agora
log show --last 2m --predicate 'eventMessage CONTAINS "LatSOF"'
# esperado: FW-Ready OK, IPC ROUND-TRIP OK, Topology 8 OK, 0 FAIL
```

Se estiver tudo certo, inclusive os alto-falantes tocando ao mesmo tempo, tire o `latsof_auto=0` dos boot-args. A partir daí ele liga sozinho a cada boot. Em Ajustes > Som > Entrada, o dispositivo aparece como **"Internal Microphone (SOF DMIC)"**. Se um app gravar silêncio, feche-o com ⌘Q e abra de novo, por causa da permissão de microfone (TCC).

## Como desfazer

**Com o macOS funcionando:**

```sh
sudo sysctl -w kern.latsof_lab="auto=0"          # para na hora
# remoção completa:
sudo rm -rf /Library/Extensions/LatSOFAudio.kext
# volta a AuxKC antiga pelo mesmo método do passo 4 (.tmp + mv, nunca cp por cima da que está em uso):
sudo cp ~/hackintosh/mic/AuxKC-antes-do-LatSOF.kc /Library/KernelCollections/AuxKC-nova.tmp
sudo chown root:wheel /Library/KernelCollections/AuxKC-nova.tmp && sudo chmod 644 /Library/KernelCollections/AuxKC-nova.tmp
shasum -a 256 ~/hackintosh/mic/AuxKC-antes-do-LatSOF.kc /Library/KernelCollections/AuxKC-nova.tmp   # os dois iguais (cb907cc6…)
sudo mv -f /Library/KernelCollections/AuxKC-nova.tmp /Library/KernelCollections/AuxiliaryKernelExtensions.kc
# reiniciar
# (ou refazer os passos 2-4 acima depois de apagar o kext, que reconstroem sem o LatSOF)
```

**Se o macOS não iniciar** (do mais simples para o mais trabalhoso):

1. **Boot-arg:** ponha `-latsofoff` nos `boot-args` do `config.plist` (a EFI é FAT32 e pode ser editada de outro sistema ou de outro pendrive) e inicie. O kext carrega mas não faz nada.
2. **Modo de segurança:** segure **Shift** ao escolher o macOS no OpenCore, ou use o boot-arg `-x`. O modo de segurança não carrega a AuxKC, ou seja, nada de `/Library/Extensions`. Dentro dele, rode a "remoção completa" acima. Atenção: os kexts NVIDIA, Wi-Fi e TGL também ficam de fora nesse modo, então a tela pode ficar sem aceleração.
3. **Recovery** (o macOS Recovery não carrega nada de `/Library`): abra Utilitários > Terminal. Com FileVault, desbloqueie o volume antes no Utilitário de Disco. Depois:

   ```sh
   ls /Volumes                              # ache o volume "… - Data"
   D="/Volumes/MacOS - Data"
   rm -rf "$D/Library/Extensions/LatSOFAudio.kext"
   cp -p "$D/Users/lucasr/hackintosh/mic/AuxKC-antes-do-LatSOF.kc" \
         "$D/Library/KernelCollections/AuxiliaryKernelExtensions.kc"
   ```

   No Recovery o `cp` direto pode ficar, porque esse sistema não está rodando. Reinicie. A AuxKC volta a ser exatamente a de antes, com os 11 kexts.

## Riscos e pendências

- **Microfones:** o 1025:171E ainda não tem confirmação de 2 microfones no PDM0. O PDM e o duty de 40-60% estão no código e vieram do Dell e do ANV15-52. Se o nível de entrada não mexer, a primeira coisa a testar é o PDM1 (linha 3703).
- **Sequoia:** nunca foi testado com 51CA. Compila e linka, mas pode se comportar diferente do Tahoe.
- **Stream emprestado:** o kext pega um stream do controlador HDA do AppleHDA para carregar o firmware. No ANV15-52 isso convive com o áudio (`hdaInit=0`), mas a combinação com AppleALC e `layout-id` 7 desta máquina não foi testada.
- **Sleep e wake:** dependem do mecanismo de retry. Se falhar, `Status` e `Wake-Retry` no ioreg mostram o motivo.
- **Se o LatSOF não servir**, o **plano B** é o GigabyteSSTMicrophone. Ele precisa trocar o subsystem em `bindPCI()` (`0x1458/0x6011` → `0x1025/0x171e`). Essa troca **ainda não foi aplicada**.

---

## 2026-12-21 19:15: microfone depois do sleep (serviço `local.latsof-wake`)
O microfone para depois do sleep. Volta com `auto=0`, 5 s de espera e `auto=1`. Isso foi automatizado por um
LaunchDaemon próprio (`/usr/local/libexec/latsof-wake` + `/Library/LaunchDaemons/local.latsof-wake.plist`), que roda essa
sequência 10 s depois de cada wake e grava em `/var/log/latsof-wake.log`. Teste 1 (19:12): a sequência rodou certa;
**falta confirmar com uma gravação no QuickTime**. O `Status` do ioreg fica `OK` mesmo com o microfone parado.
Detalhes, hashes e pendências: `wake/ESTADO.md`. Como remover: `wake/REMOVER.md`.
