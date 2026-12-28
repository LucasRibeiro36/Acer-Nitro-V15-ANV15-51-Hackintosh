# AirDrop no MT7921 com Sequoia 15.8.4: viabilidade (2026-12-21, 20:15)

Nada foi instalado e nada foi alterado no sistema. Tudo aqui é leitura de binários, logs e código.

**Veredito: precisa de ajuste no código. Com o ajuste, vale tentar como experimento, mas sem garantia.**
- O lado do Wi-Fi (checagem do AWDL) aceita o kernel 24H326.
- O lado do Bluetooth não funciona como foi publicado: 2 dos 5 patches de anúncio BLE do PR #61 não encontram os bytes no
  bluetoothd do 15.8.4. Eles precisam de uma máscara e o `AirportMtkBtPatcher` precisa ser recompilado.
- O Bluetooth atual não anuncia BLE, então a troca do Bluetooth é obrigatória na prática.
- AirDrop no 15.8.4 não está confirmado por ninguém. No 15.8.3 há um único relato, do próprio autor do PR.

Versão analisada: Arxusion/AirportMtkWlan v2.4.7 (`06e3366`, 2026-12-18), a mais nova. Código em `~/hackintosh/airdrop/src`.

## 1. O seu macOS contra o que o PR #61 espera

| | PR #61 | Esta máquina |
| --- | --- | --- |
| macOS | 15.8.3 `24H241` | 15.8.4 `24H326` (xnu-11417.140.69.714.21~3) |
| bluetoothd | 5.5.2641 | **5.5.2641** (`what`), x86_64 SHA `c61deb47…`, mas é um binário recompilado (ver abaixo) |
| IO80211Family | (não informado) | 1200.13.1, no BootKernelExtensions.kc |

### Patches do bluetoothd (`AirportMtkBtPatcher.cpp`, ramo Sequoia `< Tahoe`) [medido no binário]

Cada padrão foi procurado na fatia x86_64 do `/usr/sbin/bluetoothd`. O Patcher aplica os patches página por página
(4 KB) e nenhum padrão encontrado atravessa uma página.

| Patch | Encontrado | Observação |
| --- | --- | --- |
| ForceExtendedAdvertising | **sim**, 1× em 0x3a3473 | igual |
| ForceExtendedScanning | **sim**, 1× em 0x3a31c9 | igual |
| SetRandomAddressPerSet | **não** | o código existe em 0x49d7fe, mas o `call` mudou: `e8 5d aa d2 ff` (o PR espera `e8 59 ab d2 ff`) |
| ForceExtendedConnection | **não** | o código existe em 0x49d44e, mas o `call` mudou: `e8 04 ce d3 ff` (o PR espera `e8 00 cf d3 ff`) |
| DupFilter | **sim**, 1× em 0x6c492a | igual |
| MtkLoadRomPatch (com máscara) | sim, 1× | igual |
| Vendor 0x0a5c e chipsets 0x7cf e 0x176f (estilo BlueToolFixup) | não | **o BlueToolFixup 2.7.2 que você usa hoje tem esses mesmos padrões e também não acha nada**; o Bluetooth funciona com as variáveis de NVRAM zeradas. Não é uma regressão |

- O pacote oficial `AirportMtkBt-v2.4.7.zip` (SHA-256 `3cee470e…0c928`, igual ao digest do GitHub) tem no binário do
  Patcher os mesmos padrões exatos do código. Com ele, no 15.8.4, **SetRandomAddressPerSet e ForceExtendedConnection não
  seriam aplicados**, sem aviso no log (o log só registra os patches que dão certo).
- O ajuste é pequeno e bem delimitado: mascarar os 4 bytes do `call` nesses dois padrões. Os bytes alterados pelo patch
  ficam antes do `call`, que é mantido. Depois é preciso recompilar o `AirportMtkBtPatcher`.
- O que a falta desses dois causaria [inferido do comentário do PR]: o endereço aleatório por conjunto de anúncio não seria
  enviado (o anúncio pode ser recusado pelo controlador) e as conexões LE não usariam o caminho estendido.

### Checagem do AWDL no Wi-Fi (`mtkAwdlTahoeAbiMatches`, ramo Sequoia) [medido no BootKC]

A checagem só roda com `-mtkawdl=1` e compara 9 entradas da vtable `IO80211AWDLProtocol` do kernel em execução com
símbolos. Fiz a mesma comparação offline no `BootKernelExtensions.kc` deste Mac (script
`~/hackintosh/airdrop/ferramentas/awdlvt.py`):

| Entrada | Esperado | Resultado |
| --- | --- | --- |
| 0 | `IO80211AWDLProtocol::~IO80211AWDLProtocol` (D1) | OK |
| 299 | `IOSkywalkNetworkInterface::getSupportedWakeFlags` | OK |
| 380 | `IO80211SkywalkInterface::setInterfaceCCA` | OK |
| 420 | `IO80211SkywalkInterface::statsDump` | OK |
| 453 | `IO80211SkywalkInterface::updateInterfaceDataStats` | OK |
| 499 | `IO80211VirtualInterface::_RESERVED…15` | OK |
| 500 e 562 | `__cxa_pure_virtual` | OK |
| 563 | NULL | OK |

**A checagem aceita o kernel 24H326.**

Ficam sem conferência, porque o código não os confere em tempo de execução e eu não consigo prová-los offline:
- O layout da estrutura de registro do `awdl0` (`MtkSequoiaAwdlRegistration.hpp`: 0x130 bytes, offsets 0x0c a 0x108, MTU
  1428), tirado do 24H241.
- A numeração do evento AW (42 no 24H241).

Numa atualização de segurança essas estruturas costumam ser iguais [inferido], mas não há prova. Se estiverem
diferentes, o risco é um `awdl0` que não funciona ou um panic. As correções de `IO80211Buffer` do PR já chamam os
símbolos exportados em vez de offsets.

## 2. O AirportMtkBtFw e o AirportMtkBtPatcher reconhecem o Lite-On 04ca:3802? [lido no código]

**Sim, os dois, sem alteração.**
- `AirportMtkBtFw/Info.plist` tem a personalidade `AirportMtkBtFw_MT7921_04ca_3802` (IOUSBHostDevice, idVendor 1226,
  idProduct 14338).
- `AirportMtkBtPatcher/MtkBtIds.hpp` tem `{0x04CA, 0x3802}` em `kNonBamMt7921Ids`.

No Sequoia o Patcher troca o VID:PID por 13d3:3568 no registro, mas o bluetoothd 15.8.3 só escolhe o transporte "USB SRS"
para 0489:E0D8 (issue #51, análise de `meivenn`). O controlador continua aparecendo como `THIRD_PARTY_DONGLE`, como hoje.

## 3. Dá para manter o Bluetooth atual?

**Não, na prática.** [medido no log do bluetoothd, últimos 30 min]
- Hoje o Mac **escaneia** BLE (6 a 8 anúncios por varredura, dispositivos encontrados), mas **não anuncia**: toda tentativa
  termina em `Server.LE.Advertise: Stack is not started, updateAdvertisement returning`.
- O AirDrop precisa de anúncio BLE para o Mac ser visto e para acordar o outro aparelho. Os patches que fazem o anúncio
  funcionar no Sequoia (BTLEAdvFixup) e a reescrita da event mask (bit 12) existem só no `AirportMtkBtPatcher`.
- O README do Arxusion manda remover `BlueToolFixup`, `SimpleMtkBtFw` e `SimpleMtkBtPatcher`. A combinação dos seus
  `SimpleMtkBtFw` e `BlueToolFixup` só com o `AirportMtkBtPatcher` não foi testada por ninguém.
- Efeito colateral conhecido no Sequoia com o Bluetooth do Arxusion (issue #51): fones genéricos funcionam, AirPods não
  tocam (a falha é do lado da Apple, AACP). O seu JBL deve continuar funcionando [inferido].

## 4. Issues abertas (GitHub, lidas em 2026-12-21)

| # | Sistema e chip | Situação |
| --- | --- | --- |
| #61 (PR, fechado) | Sequoia 15.8.3, MT7921 | autor diz "AirDrop works both directions", ~2,5 MB/s. **Único relato no Sequoia.** O doc `awdl-sequoia-24H241.md` do mesmo PR diz que o factory "has not been observed creating a working `awdl0`" |
| #51 | Sequoia 15.8.3, MT7921 0489:e0cd | Bluetooth resolvido na v2.4.5+; AirPods não tocam. Nada sobre AirDrop |
| #11 | Sequoia 15.8.3, MT7922 | congelamento total do sistema pouco depois do Wi-Fi subir |
| #49 | Tahoe, MT7922 | AirDrop iPhone → Mac recebe 0 bytes em 2 de 3 tentativas |
| #41 | Tahoe | os dois Macs se veem, mas a transferência falha (AWDL preso no canal da rede) |
| #39, #43 | Tahoe, MT7921 | AirDrop só num sentido |
| #36, #55 | Tahoe | `awdl0` transmite mas não recebe / não completa |
| #46 | Tahoe, MT7921K | falha de boot com o pacote completo |

Nenhuma issue trata do 15.8.4. O README marca o MT7921 como "Bidirectional AirDrop verified (#39)", mas a #39 é no Tahoe
e continua aberta como "AirDrop still one-way".

## 5. Resposta

**Precisa de ajuste no código; depois disso, vale tentar só como experimento.**

O que está a favor:
- A checagem do AWDL bate.
- O bluetoothd tem a mesma versão.
- 3 dos 5 patches de anúncio batem sem mudança e os 2 restantes estão no mesmo lugar, só com outro `call`.
- O seu Bluetooth é reconhecido pelos dois kexts do Arxusion.

O que está contra:
- É preciso recompilar o `AirportMtkBtPatcher` com a máscara.
- A troca do Bluetooth é obrigatória (sai o que hoje funciona com áudio).
- A estrutura de registro do `awdl0` não foi conferida no 24H326.
- Há um único relato de AirDrop no Sequoia, e muitos relatos de AirDrop parcial no Tahoe.
- O Wi-Fi teria de usar o kext do pacote completo (AWDL=1) em vez do só de Wi-Fi que hoje volta do sleep, e com
  `-mtkawdl=1`. O comportamento no sleep com AWDL não foi medido aqui.

Se você der ok para a Parte 2, o primeiro passo é eu preparar e compilar o `AirportMtkBtPatcher` com os dois padrões
mascarados e conferir no binário compilado que todos os 5 batem no bluetoothd deste Mac. Isso é feito antes de qualquer
EFI ou instalação.

## Arquivos
- Código: `~/hackintosh/airdrop/src` (clone de Arxusion/AirportMtkWlan, tag v2.4.7).
- BlueToolFixup para comparação: `~/hackintosh/airdrop/ref/brcm` (acidanthera/BrcmPatchRAM `eea2846`).
- Pacote de Bluetooth baixado só para leitura: `~/hackintosh/airdrop/pkg-leitura/AirportMtkBt-v2.4.7.zip`
  (`3cee470e815b3ee986ab45079c87acda72a9ff1193892f1747e28f962a60c928`).

---

## Parte 2, passo 1: AirportMtkBtPatcher recompilado com os dois padrões mascarados (2026-12-21, 20:30)

Nada foi instalado e a EFI não foi tocada.

**Receita validada primeiro** [medido]. A v2.4.7 sem alteração, compilada aqui (`bluetooth/build-bluetooth.sh`, CLT clang
17, MacKernelSDK `3f75008`), tem em relação ao `AirportMtkBtPatcher` oficial:
- os mesmos símbolos;
- `__cstring` e `__const` do mesmo tamanho;
- as mesmas tabelas de padrões.

Só o `__text` difere (11 216 contra 10 912 bytes), por causa do compilador.

**Mudança** (branch `airdrop-24H326`, commit `94205dd`, `patches/0001-btleadvfixup-24H326-masks.patch`):
- SetRandomAddressPerSet e ForceExtendedConnection passam a usar `findAndReplaceWithMask`, com os 4 bytes do deslocamento
  do `call` fora da busca.
- A substituição é a mesma do PR: SetRandomAddressPerSet troca o `xor edi,edi` e o `call` inteiro por NOPs;
  ForceExtendedConnection troca o `movzx edi,[rbp-0xa2]` por `mov edi,1` e mantém o `call`.
- Os outros três patches não mudaram.

**Binário novo** (`~/hackintosh/airdrop/build-24H326/AirportMtkBtPatcher.kext`):
- Compilou sem erro nem aviso.
- `AirportMtkBtPatcher`: `b0d4dac303b389900d4bc7ed669bdd8826910773d6edd6f3def613253256589d`.
- `Info.plist`: `618a1dfc4f05eb20ceaa4f568cf6ef9f8cdd9acb3bc61f75b4b654e78ee60b78`, igual ao oficial (versão 2.4.7,
  pede Lilu ≥ 1.2.0; aqui o Lilu é 1.7.2).
- Os imports (329 símbolos) são iguais aos do oficial.

**Simulação no bluetoothd deste Mac** (`ferramentas/simula-patcher.py`):
- Página por página (4 KB), com a regra de máscara do Lilu, usando tabelas que confirmei estarem no binário compilado.
- **5 de 5 aplicados**, cada um em um único lugar, nenhum atravessando uma página:

| Patch | Onde | Antes → depois |
| --- | --- | --- |
| ForceExtendedAdvertising | 0x3a3473 | `0f 84 38 01 00 00` → NOPs; `ff 91 c0 07 00 00` → `b8 01 00 00 00 90` |
| ForceExtendedScanning | 0x3a31c9 | idem, com `ff 91 48 08 00 00` |
| SetRandomAddressPerSet | 0x49d7fe | `31 ff e8 5d aa d2 ff` → 7 NOPs |
| ForceExtendedConnection | 0x49d44e | `0f b6 bd 5e ff ff ff` → `bf 01 00 00 00 90 90`; `call` mantido |
| DupFilter | 0x6c492a | igual ao PR |

**O que isto prova e o que não prova:**
- Prova que o Patcher novo encontra e altera os 5 pontos no bluetoothd do 15.8.4, do mesmo jeito que o PR faz no 15.8.3.
- Não prova que o anúncio BLE passa a funcionar, nem que o AirDrop funciona. Isso só aparece com o kext carregado (a
  troca do Bluetooth na EFI), que ainda não foi feita.
- O ponto do `awdl0` (estrutura de registro do 24H241) continua sem conferência.

Próximos passos da Parte 2, ainda não feitos: baixar o pacote completo de Wi-Fi (`AirportMtkWlan-Sequoia-v2.4.7.zip`,
SHA-256 publicado `14d54358…6560e`), a lista do que entra e sai, o PROMPT-LINUX.md e o DESFAZER.md.
