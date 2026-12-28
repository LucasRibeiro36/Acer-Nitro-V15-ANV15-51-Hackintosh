# Wi-Fi MT7921: Parte 1, diagnóstico e pesquisa

Data: 2026-12-21. Máquina: Acer Nitro ANV15-51, MT7921 `14c3:7961`, macOS 15.8.4 (`24H326`, Darwin 24.6.0).
Nada foi instalado nem alterado. Downloads de pesquisa ficaram no scratchpad temporário, fora do sistema.

Legenda: **[medido]** = visto nesta máquina ou nos arquivos; **[lido]** = afirmado por terceiros (release, PR, README);
**[inferido]** = minha conclusão, sem prova direta.

---

## 1. Kexts em /Library/Extensions [medido]

| Kext | Bundle ID | Versão (build) | Dono |
| --- | --- | --- | --- |
| AirportMtkWlan.kext | com.flxxxxddd.AirportMtkWlan | 1.5.0 (1.5.0) | root:wheel |
| AppleIntelTGLCompat.kext | org.b00t0x.AppleIntelTGLCompat | 0.8.1 | root:wheel |
| AppleIntelTGLGraphics.kext | com.apple.driver.AppleIntelTGLGraphics | 16.0.32 (16.0.0) | root:wheel |
| AppleIntelTGLGraphicsFramebuffer.kext | com.apple.driver.AppleIntelTGLGraphicsFramebuffer | 16.0.32 (16.0.0) | root:wheel |
| HighPointIOP.kext | com.highpoint-tech.kext.HighPointIOP | 4.4.5 | root:wheel |
| HighPointRR.kext | com.highpoint-tech.kext.HighPointRR | 4.22.1 | root:wheel |
| LatSOFAudio.kext | com.hackintosh.LatSOFAudio | 1.1.29-acer-rpl.5 (1.1.29) | root:wheel |
| NMTrustList.kext | com.nullmoth.NMTrustList | 1.0.0 | root:wheel |
| NVAccel.kext | com.nullmoth.NVAccel | 3.4.1 | root:wheel |
| NVRM.kext | com.nullmoth.NVRM | 3.4.1 | root:wheel |
| NVRMAGDC.kext | com.nullmoth.NVRMAGDC | 3.4.1 | root:wheel |
| NVRMFB.kext | com.nullmoth.NVRMFB | 3.4.1 | root:wheel |

São 12 kexts. Na Parte 3, a coleção nova precisa ter exatamente estes 12.

Kext atual: binário SHA-256 `7c9546fba1228cd029d04732d5b2577aa42228799d19f5f4b486814d5547c278`,
UUID `75C1C221-71E5-372F-AA94-F3C6BAF2FE07`, assinatura ad-hoc, data 21/12 10:56.

Bluetooth, carregado pela EFI e fora de /L/E [medido]: `SimpleMtkBtFw` 1.1.0, `SimpleMtkBtPatcher` 1.1.0 (laobamac),
`BlueToolFixup` 2.7.2, `Lilu` 1.7.2.

Estado agora (uptime de 3 min, sem sleep desde o boot): `en1` (Wi-Fi) ativo com IP 192.168.0.8 e `en0` (cabo) ativo com
192.168.0.7 [medido].

## 2. O que o pos-sleep.txt mostra sobre o Wi-Fi

Linha do tempo [medido, log + `pmset -g log`]:

| Hora | Evento |
| --- | --- |
| 13:18:24 | `SimpleMtkBtFw` configura o BT via USB |
| 13:18:29 | `AirportMtkWlan` inicia: `IOPCIEDeviceWrapper::super start succeed`, `ieee80211_ifattach`, airportd liga o rádio (`setPOWER … 0:1`) |
| 13:24:04 | `kIOMessageSystemWillSleep` para o airportd |
| 13:24:19 | Sleep (software, TCPKeepAlive ativo) |
| 13:25:17 | **DarkWake** de 45 s (motivo `XDCI CNVW`), com movimento do airportd |
| 13:26:02 | Maintenance sleep |
| 13:26:12 | Wake completo: `HasPoweredOn`; às 13:26:12.40 o airportd pede rádio ligado (`setPOWER power_state 0:1 …`) |
| 13:26:12 → 13:28:28 (fim) | **Nada mais do driver.** Não há scan, associação nem link. O airportd abre e fecha user clients do IO80211 a cada 4–9 s até o fim do log (133 `destroyEventPipe`), o que parece um airportd tentando de novo sem resposta [inferido] |

O que o log **não** mostra, e por quê:
- As mensagens de sleep e wake do driver (`suspend flags=…`, `resume lpctl=…`, `resume: firmware reload scheduled`,
  `resume: driver own failed, trying WFSYS reset`) existem no binário, mas o driver as grava em `MtkDebugLog` no
  IORegistry, não no log unificado [medido no código-fonte]. Por isso o pos-sleep.txt não permite saber se a recarga do
  firmware no wake funcionou ou falhou. Esse log se perde no reboot.
- Os `removeCapture` do corecapture às 13:25:30 não servem de diagnóstico: o mesmo aconteceu às 13:21:34, antes do sleep.

Como a 1.5.0 trata o wake [medido no código de `~/nmx-build/wifi5/src`]:
- `setPowerStateOff()`: `disableAdapter()` + `MtkMwx::suspend()`, que para a interface e mascara as interrupções.
- `setPowerStateOn()`: chama `MtkMwx::resume()`, que tenta recuperar o chip e **só agenda** a recarga do firmware numa
  task assíncrona (`sc_hard_reset=1; mwx_reset()`). Depois disso **não religa o adaptador** e **não avisa o airportd**
  (`APPLE80211_M_POWER_CHANGED`). A interface só volta se o airportd chamar `setPOWER`, e foi o que aconteceu às 13:26:12.40.
- Hipótese [inferido, sem prova no log]: o `setPOWER` do airportd chegou ~170 ms depois do wake, possivelmente com a
  recarga do firmware ainda rodando. O `enableAdapter()` teria corrido contra o reset e o driver ficou parado sem estado
  coerente para o airportd.

Observação fora do escopo: o log tem uma linha por segundo com `com.laobamac.SimpleMtkBtPatcher(1.1)[…]@0xffffff8004eb9000`
(é o kext de BT da EFI aparecendo em algum dump de backtrace periódico). Não investiguei, só registro.

## 3. De onde veio o kext instalado [medido]

```
laobamac/SimpleMtkWlan            (original, HAL MediaTek; sem releases)
 └─ flxxxxddd/SimpleMtkWlan        (fork GitHub; branch mt7921-fixes; tags v1.1.0 … v1.5.0)
     │   v1.5.0 = 9a9c2ea "v1.5.0: sleep/wake works" (2026-10-18). Sem commits novos desde então.
     ├─ nmx-wifi5 (local, ~/nmx-build/wifi5/src) = v1.5.0 + 8 patches  ← O QUE ESTÁ INSTALADO
     ├─ e5u/SimpleMtkWlan v1.6.0 (2026-10-30; "Sequoia not tested on hardware")
     ├─ tinywifi (PR #2, cache DMA)
     └─ Arxusion/AirportMtkWlan       (não é marcado como fork, mas contém 9a9c2ea: v1.5.0 + 135 commits)
          numeração continua: v1.5.1 … v2.4.7 (2026-12-18), mesmo bundle ID com.flxxxxddd.AirportMtkWlan
```

Outros com nome parecido, de outra linhagem ou sem relação: `mnnobre/AirportMtkWlan` 0.1.0 (experimental),
`OverlordDev` (v1.2 só para Tahoe), `jigyanshu-codes` 1.7.0, `Giraffe12311/AirportMtkWlan-27` (macOS 27),
`Wado729` (MT7927).

**O binário instalado não é nenhuma release pública.** Não bate com a Sequoia RELEASE (`16469db4…`) nem com a DEBUG
(`4b87a515…`) da v1.5.0 do flxxxxddd. É um build local: `git describe` = `v1.5.0-8-g807f4a1`, branch `nmx-wifi5`, e o
`build.log` aponta `build/Debug/sequoia` (é **Debug**). Esse build gera o SHA `7c9546fb…`, igual ao instalado.

Patches do nmx-intel (`~/nmx-intel/source-fixes/wifi/flx-v1.5.0/`):

| Patch | O que faz | Na 2.4.7 do Arxusion? |
| --- | --- | --- |
| 0001 | `-nvoff` / `-mtkwlanoff` deixam a placa em paz (boot seguro) | **Parcial**: `-mtkwlanoff` existe, `-nvoff` **não** |
| 0002 | drenar a fila sem `thread_call_cancel_wait` (KPI privada) | Não é importada pelo binário 2.4.7 [medido, `nm -u`] |
| 0003 | knob NVRAM `nullmoth-wifi-band` | **Sim** (string e código presentes; hoje a variável não está definida) |
| 0004 | preferir 5 GHz por padrão | provável (mesmo código do knob) [inferido] |
| 0005 | TX pela adaptação de taxa do firmware | reescrito upstream (PRs #12, #37) [lido] |
| 0006 | lock na limpeza do anel TX (panic `m_free`) | equivalente no PR #27 "harden TX DMA cleanup" [lido] |
| 0007 | limpar `F_BGSCAN` | **Sim** (PR #27) |
| 0008 | buffers DMA com cache (tinywifi) | equivalente nos PRs #31/#34 (memória cacheável) [lido] |

Obs.: `~/nmx-intel/docs/knowledge/wifi.md` ainda cita o hash `69536f72` e diz que **"Sleep is off on this machine,
so Wi-Fi across sleep/wake is untested"**. A instalação atual (10:56 de hoje) é outra.

## 4. Versões candidatas (Sequoia + MT7921)

| Versão | Data | Sequoia | MT7921 | Sleep/wake |
| --- | --- | --- | --- | --- |
| **Arxusion v2.4.7** (mais nova; **não há commits depois dela**) | 2026-12-18 | sim, 15.2+, testada em 15.8.3 `24H241` (PR #61) | sim | S3 reescrito (ver abaixo) |
| flxxxxddd v1.5.0 (base atual) | 2026-10-18 | sim | sim | "sleep/wake works", mas é a versão que falha aqui |
| e5u v1.6.0 | 2026-10-30 | "não testado em hardware" | sim | nada novo |
| OverlordDev v1.2 | 2026-11-11 | **não** (só Tahoe) | — | — |

### O que mudou no wake (S3) desde a 1.5.0, na linha do Arxusion [lido nas releases + medido no código v2.4.7]

| Versão | Mudança |
| --- | --- |
| v2.1.0 | `setPOWER`: `resume()` antes de `enableAdapter`, emite `APPLE80211_M_POWER_CHANGED` (WiFiAgent/Control Center sincronizados), evita corrida de suspensão assíncrona ao ligar e desligar o rádio |
| v2.1.2 | verificações de nulo em `setPowerStateOff/On`, `enableAdapter/disableAdapter` |
| v2.1.4 | ASPM/L1SS desligado na placa e na ponte também no **resume** (`-mtkallowaspm` reverte) |
| v2.2.3 | recuperação de LPCTL/deep sleep do firmware (ciclo `fw_pmctrl → drv_pmctrl`) |
| **v2.3.0** | **`systemPower(true/false)`**: suspensão S3 com prazo de 12 s, **detecção de perda de energia no wake** (`MT_TOP_MISC2_FW_N9_RDY`) e **recarga automática do firmware**; `amtk_syspm=0` desliga |
| v2.4.4 | escalada no wake: FLR → **ciclo PCIe D3hot→D0** → WFSYS reset quando o driver-own trava (#47) |

No código da 2.4.7, `setPowerStateOn()` **espera** o `systemPower(false)`; se der certo, chama `enableAdapter()` e
envia `APPLE80211_M_POWER_CHANGED`. Ou seja, corrige justamente a lacuna da seção 2. Também publica no ioreg
contadores úteis para o teste: `MTKSysPMSuspends`, `MTKSysPMResumes`, `MTKSysPMFwReloads`, `MTKSysPMFailures`,
`MTKSysPMLastError`, `MTKWakeResumeStatus`.

Issues e PRs (61 no total) [lido]: **nenhuma** issue relata Wi-Fi do **MT7921 no Sequoia** voltando ou falhando
depois do sleep. As únicas provas de sleep/wake são do **MT7922** (#43, PR #44; README: "sleep/wake & multi-channel
verified") e de Bluetooth no Tahoe (PR #54). Issues abertas relevantes: #62 (AP WPA2/WPA3 de transição instável),
#47 ("Wifi not working", genérica), #11 (MT7922 Sequoia congela).

## 5. Recomendação

**Versão: Arxusion/AirportMtkWlan v2.4.7, pacote `AirportMtkWlan-Sequoia-WiFi-v2.4.7.zip` (só Wi-Fi, build `WIFI_ONLY`).**

Por quê:
1. É descendente direta da sua base (v1.5.0 + 135 commits) e usa o mesmo bundle ID, então é troca 1:1 do kext.
2. É a única linha com trabalho no wake do S3 depois da 1.5.0, e o código novo cobre exatamente o ponto fraco do
   wake da 1.5.0 (recarga síncrona, religar o adaptador, avisar o airportd, escalada D3/FLR/WFSYS).
3. Tem build para Sequoia testado no MT7921 em 15.8.3 (PR #61), e já traz o knob `nullmoth-wifi-band` e o fix de bgscan.

Conferido no pacote [medido]:
- SHA-256 do zip = `1e1db1d60b64ffafa299ec0808eda4a0066258119fedff1eb30c8ac08df7c086`, **igual ao digest publicado** no GitHub.
- Contém só `AirportMtkWlan.kext`, versão 2.4.7, bundle `com.flxxxxddd.AirportMtkWlan`, x86_64, mesmas
  `OSBundleLibraries` da 1.5.0, mais o ID `14c3:7920` no match.
- Gate de SO no código: carrega só com Darwin 24.x, x ≥ 2. O kernel daqui é 24.6, OK.
- **Kext sem assinatura** (a atual é ad-hoc). O `csr-active-config` daqui é `0x0A43`, que inclui
  `CSR_ALLOW_UNTRUSTED_KEXTS`, então deve aceitar. Se o kmutil reclamar, a saída é assinar ad-hoc localmente.
  Verifico na Parte 2.
- Usa 11 símbolos a mais que a 1.5.0 (todos KPIs públicos: `IOService::copyMatchingService`, `IOMapper`,
  `thread_call_enter_delayed`, etc.). A resolução contra o kernel atual será verificada na Parte 2.

### Existe prova de que corrige o sleep? **Não.**
Não há relato nem teste público de MT7921 + Sequoia + Wi-Fi atravessando S3 com a 2.4.7. A recomendação se apoia
em (a) o código de wake ter sido reescrito no ponto que provavelmente falha aqui e (b) sleep/wake verificado no
MT7922, que usa a mesma HAL. Também não tenho prova da causa exata aqui, porque o log do driver (ioreg) não foi
capturado. O teste da Parte 4 é que decide.

### ⚠️ Riscos que você precisa aceitar antes do ok

1. **Reset do Bluetooth no boot (o mais importante).** Mesmo no build só de Wi-Fi, ao iniciar a 2.4.7 faz um
   **reset do subsistema BT** (`BTSYS_RST`, para ajudar o `AirportMtkBtFw` em warm reboot) e agenda um **reset da
   porta USB do BT** 15 s depois. O reset da porta é pulado se o BT USB já estiver presente; o reset do subsistema,
   não [medido no código e nas strings do binário]. Aqui o `SimpleMtkBtFw` sobe o firmware do BT às 13:18:24 e o
   Wi-Fi (AuxKC) inicia às 13:18:29, **depois**. Então a 2.4.7 resetaria um BT já inicializado. Se o `SimpleMtkBtFw`
   1.1.0 não reenviar o firmware quando o dispositivo reenumerar, **o Bluetooth para** [inferido; não testado].
   - Desligar exige boot-arg `-mtknobtsubsysreset` (e `-mtkbtportresetoff`). Seus boot-args vêm da EFI, que eu
     não mexo.
   - Alternativa sem tocar na EFI: **compilar a v2.4.7 `WIFI_ONLY` do código-fonte** com esses dois resets
     desligados por padrão, mais o `-nvoff` de volta (patch pequeno, no estilo dos do nmx). É mais trabalho e
     um binário não oficial, mas deixa o BT intacto.
   - Você escolhe: **(A)** pacote oficial e testar o BT na Parte 4 (desfazer pronto), ou **(B)** build próprio sem
     os resets de BT.
2. **Aviso do README**: "remova `SimpleMtkBtFw`/`SimpleMtkBtPatcher` antes de usar AirportMtkWlan". O próprio
   README descreve o pacote só de Wi-Fi como "untouched Bluetooth", então leio o aviso como dirigido ao pacote
   completo ou a misturas de versões [inferido]. Junto com o item 1, é motivo para checar o BT logo no primeiro boot.
3. **Boot seguro**: na 2.4.7 o `-nvoff` (o "Start once without NVIDIA driver" do OpenCore) **não** desliga mais o
   Wi-Fi; só o `-mtkwlanoff` desliga (no B eu religo o `-nvoff`). O DESFAZER.md vai prever isso.
4. **Wi-Fi 6 (HE) por padrão** no MT7921, diferente da 1.5.0. Velocidade e associação podem mudar; issue #62 aberta
   com AP WPA2/WPA3 em modo de transição.
5. Deixa de ser o build Debug local: perde as 8 personalizações exatas do nmx (a maioria tem equivalente upstream,
   ver tabela da seção 3).

## 6. AirDrop (só pesquisa, nada ativado)

- **O pacote só de Wi-Fi não serve para AirDrop.** Ele é compilado com `WIFI_ONLY`/`MTK_WIFI_ONLY`, AWDL desligado
  ("AWDL disabled", README), e mantém a guarda da issue #45 que rejeita a criação de interface virtual
  (`awdl0`) [lido + código]. Mesmo com `-mtkawdl=1`, o build só de Wi-Fi fica sem AWDL.
- Para AirDrop seria preciso o kext do pacote completo (`AirportMtkWlan-Sequoia-v2.4.7.zip`, build `AWDL=1`) com
  `-mtkawdl=1` nos boot-args (isto é, na EFI).
- **Trocar o Bluetooth**: na prática, sim [inferido]. A descoberta do AirDrop usa BLE (Continuity). As correções de BLE
  para o Sequoia (patches `BTLEAdvFixup` de advertising estendido + bit 12 da event mask, PR #61) estão no
  `AirportMtkBtPatcher` do Arxusion, que pede **remover `BlueToolFixup`, `SimpleMtkBtFw` e `SimpleMtkBtPatcher`**
  e mudar NVRAM na EFI (`bluetoothInternalControllerInfo`, `bluetoothExternalDongleFailed`). Com o seu
  `SimpleMtkBt` + `BlueToolFixup`, não há relato de AirDrop funcionando.
- **Riscos do `-mtkawdl=1`**:
  1. Feito e medido **só no 15.8.3 (`24H241`)**. Aqui é **15.8.4 (`24H326`)**. A guarda confere 8 slots da vtable
     `IO80211AWDLProtocol` contra o kernel em execução; se não baterem, o AWDL fica desligado sem quebrar. Mas outros
     offsets do port Sequoia (`IO80211Buffer`, registro de filas) foram obtidos por engenharia reversa do 24H241 e
     não são verificados em tempo de execução [lido + código].
  2. O próprio doc (`docs/awdl-sequoia-24H241.md`) diz que o factory "has not been observed creating a working
     `awdl0`", enquanto a release fala em AirDrop bidirecional a ~2,5 MB/s. As fontes se contradizem.
  3. Histórico: `-mtkawdl` já **congelou o boot** no MT7921 (issue #24, Tahoe). Há issues abertas de AirDrop de mão
     única ou com 0 bytes (#49, #41, #39, #55).
  4. AWDL visita outros canais e pode atrapalhar o Wi-Fi normal. O doc pede para confirmar que "infrastructure
     Wi-Fi stays up".
  - Resumo: no 15.8.4 o AirDrop seria experimental, exigiria mexer na EFI e no Bluetooth que hoje funciona, e não
    deve ser misturado com o teste de sleep.

## Fontes

- Arxusion: https://github.com/Arxusion/AirportMtkWlan (releases v1.5.1–v2.4.7, PRs #54, #60, #61, issues #1–#62,
  `README.md` e `docs/awdl-sequoia-24H241.md` na tag v2.4.7, código `AirportMtkWlan/AirportItlwmV2.cpp`,
  `AirportMtkWlan/MtkAwdlInterface.cpp`, `SimpleMtkWlan/hal_mwx/MtkMwx.cpp`)
- flxxxxddd: https://github.com/flxxxxddd/SimpleMtkWlan (releases v1.1.0–v1.5.0, `SHA256SUMS.txt`)
- e5u v1.6.0: https://github.com/e5u/SimpleMtkWlan/releases/tag/v1.6.0
- OverlordDev: https://github.com/OverlordDev/SimpleMtkWlan/releases
- Local: `~/nmx-build/wifi5/src` (git), `~/nmx-intel/source-fixes/wifi/flx-v1.5.0/`, `~/nmx-intel/docs/knowledge/wifi.md`

## Próximo passo (Parte 2, só com seu ok)

Preciso de duas respostas:
1. **A** (pacote oficial `AirportMtkWlan-Sequoia-WiFi-v2.4.7.zip`) ou **B** (compilar a v2.4.7 `WIFI_ONLY` sem os
   resets de BT e com `-nvoff`)?
2. Ok para a Parte 2 (baixar ou compilar em `~/hackintosh/wifi`, conferir hash e símbolos, e passar os comandos de
   backup do kext e da AuxKC atuais)?

Dica para comparar depois: se o Wi-Fi cair num wake **antes** da troca, rode
`bash ~/nmx-build/wifi5/out/mtklog.sh > ~/hackintosh/wifi/mtklog-1.5.0-pos-wake.txt` **antes de reiniciar**. Esse
log do driver é o que falta para provar a causa na 1.5.0.

---

# Escolha: opção C (pacote oficial v2.4.7 só de Wi-Fi + boot-args para desligar o reset do BT)

## C.1 O mtklog-1.5.0-pos-wake.txt confirma a hipótese? **Não dá para dizer.**
O arquivo foi gravado às 16:20, no boot atual (uptime de 11 min), e o `pmset -g log` não tem **nenhum** sleep depois
do de 13:26 (boot anterior). O log do driver vai de [8.9 s] a [665.8 s] sem nenhum `suspend` ou `resume`: só attach,
scans e associação normais. Ele não confirma nem refuta a hipótese. Para isso, o log precisa ser capturado depois de um
wake que falhe, antes de reiniciar.

## C.2 Boot-args que desligam os resets de Bluetooth (código da v2.4.7, conferidos no binário oficial)

| Caminho de reset (todos em `AirportMtkWlan/AirportItlwmV2.cpp`) | Quando | Boot-arg | No binário só Wi-Fi |
| --- | --- | --- | --- |
| `resetBtSubsystem()` logo depois do `attach()` em `start()` (l. 993–1020) | boot, ao iniciar o driver | **`-mtknobtsubsysreset`** | sim |
| `btPortResetThread` agendado 15 s depois do `start()` (l. 1193–1210), até 4 tentativas a cada 15 s | boot | **`-mtkbtportresetoff`** (a thread nem é criada) | sim |
| dentro da thread: reset BTSYS "tardio" (l. 784–818) | boot | `-mtknolatesubsysreset` (redundante: com `-mtkbtportresetoff` a thread não existe) | sim |
| dentro da thread: reset da porta xHCI HS10 `0x14a00000` (l. 824–914) | boot | coberto por `-mtkbtportresetoff` | — |

- **Wake:** `resetBtSubsystem` só é chamado nesses dois lugares e a thread só é agendada no `start()`. O caminho de
  wake (`setPowerStateOn` → `systemPower(false)`) **não** reseta o BT [medido no código]. O wake faz WFSYS reset,
  FLR ou ciclo D3 na **função PCIe do Wi-Fi**, como a 1.5.0 já fazia (o D3 é novo), e não mexe no BT, que é USB.
- **Por que `-mtkbtportresetoff` é obrigatório aqui:** a thread considera o BT "presente" só com idVendor `0x0e8d`
  ou `0x13d3`. O seu BT é **`04ca:3802` (Lite-On), em `Wireless_Device@14700000`** [medido no ioreg]. Sem esse
  boot-arg, a 2.4.7 acharia o BT ausente e, até 4 vezes, faria o reset BTSYS tardio e tentaria resetar a porta HS10
  (`0x14a00000`, que nem é a do BT; hoje está vazia).
- **Desligar atrapalha o Wi-Fi?** Não [medido no código + inferido]. As rotinas só escrevem em registradores do
  domínio BT (`BT_SUBSYS_RST`, `EP_RST_OPT`, UDMA do BT) e no PORTSC do xHCI. Nenhum estado do Wi-Fi depende
  delas. A 1.5.0, que funciona, não tem nenhuma delas. Os boot-args só devolvem esse comportamento.
- Comentário enganoso no código: fala em `-mtkbtnoforcereset`, que **não existe** no binário. O reset forçado só
  liga com `-mtkbtforceportreset`, que fica desligado por padrão.
- **Boot-args a acrescentar:** `-mtknobtsubsysreset -mtkbtportresetoff`. A 1.5.0 ignora os dois, então podem entrar
  na EFI antes da troca do kext. É até melhor que entrem antes.

## Parte 2: preparação

### 2.1 Download e hash [medido]
`~/hackintosh/wifi/v2.4.7/AirportMtkWlan-Sequoia-WiFi-v2.4.7.zip`. O SHA-256 `1e1db1d6…c086` é **igual** ao digest
publicado pelo GitHub. O zip tem só `AirportMtkWlan.kext`, extraído em `v2.4.7/pacote/`. Hashes em `HASHES.txt`.

### 2.2 Sequoia, kernel e símbolos [medido]
- Gate no código: `start()` só segue com `version_major == 24 && version_minor >= 2` (o binário importa
  `_version_major` e `_version_minor`). O kernel daqui é **24.6.0**: aceito.
- `kmutil libraries -p … --undef-symbols`: **959 de 959** símbolos resolvidos no `BootKernelExtensions.kc` atual
  (kpi 24.6.0, IO80211Family 1200.13.1, IONetworkingFamily 3.4, corecapture 1.0.4, IOSkywalkFamily). Saída em
  `v2.4.7/kmutil-libraries.txt`.
- Contraprova: o build de **Tahoe** da mesma release deixa **7** símbolos sem resolver aqui
  (`IO80211InfraInterface::setLinkState…`, `IOSkywalkNetworkInterface::setRxFlowSteering`, etc.). O pacote baixado é
  mesmo o ABI do Sequoia.
- `kmutil print-diagnostics`: "Dependencies: OK". Os erros que aparecem são (a) dono 501:20, que some com
  root:wheel na instalação, e (b) "Bad code signature", **idêntico ao da 1.5.0 instalada** (ad-hoc).
- **Assinatura:** o kext oficial vem **sem assinatura** e não vou assinar, para manter o binário publicado.
  Prova de que funciona assim: `LatSOFAudio`, `NVAccel`, `NVRMFB`, `NVRMAGDC` e `NMTrustList` são totalmente sem
  assinatura e estão na AuxKC atual (`csr-active-config` 0x0A43 permite kexts não confiáveis). Se o `kmutil create`
  recusar na Parte 3, a alternativa é `codesign -s -` numa cópia (muda o hash do binário).

### 2.3 AuxKC atual [medido]
UUID `4ADB06A7-B270-4837-3BC5-D07413244303`, 27 983 872 bytes, SHA-256 `7a8315b2…bdc1`, **13 kexts**: os 12 de
`/Library/Extensions` + `com.apple.driver.AppleMobileDevice` (de `/Library/Apple/System/Library/Extensions`, que o
`kmutil create` inclui sozinho, como no microfone). A coleção nova tem que ter os mesmos 13, com AirportMtkWlan 2.4.7
no lugar da 1.5.0.

### 2.4 Backups (comandos com sudo, um por vez; destino `~/hackintosh/wifi/backup/`)
1. `sudo ditto /Library/Extensions/AirportMtkWlan.kext ~/hackintosh/wifi/backup/AirportMtkWlan-1.5.0-nmx.kext`
2. `sudo cp -p /Library/KernelCollections/AuxiliaryKernelExtensions.kc ~/hackintosh/wifi/backup/AuxKC-antes-wifi-2.4.7.kc`
Depois de cada um, confiro os hashes contra `HASHES.txt`.

### Ordem para a Parte 3
1. Linux: boot-args no pendrive (`PROMPT-LINUX.md`) e cópia de plano B com `-mtkwlanoff`.
2. macOS: conferir `nvram boot-args` com os dois novos e o BT funcionando com a 1.5.0.
3. Só então a troca do kext e da AuxKC.

---

## C.1 (atualizado 16:51): mtklog depois de um wake real com a 1.5.0, que **confirma a falha e localiza a causa**
Sleep 16:42:55 → DarkWake 16:48:03 (45 s) → sleep 16:48:48 → wake 16:50:24. Log gravado às 16:50, com `en1` **inactive**.
O relógio do log (`[s]`) não conta o tempo em sleep.

| t (s) | Evento (driver 1.5.0) |
| --- | --- |
| 2026.857 | `suspend flags=0x8802 fw_loaded=1` (sleep normal: deauth, link down) |
| 2033.018 | DarkWake: `setPowerStateOn` → `resume lpctl=0x00000000` → `firmware reload scheduled` → `hard reset: reloading firmware` |
| 2033 → 2081 | **nada**: a recarga agendada nunca registra conclusão (48 s de DarkWake) |
| 2081.492 | `setPowerStateOff` → `suspend … fw_loaded=0` (a recarga não terminou) |
| 2087.531 | wake: `setPowerStateOn` → `resume` → `firmware reload scheduled` → `hard reset: reloading firmware` |
| 2088.682 | +1,15 s: o airportd liga o rádio → `HAL enable begin` → `preinit` |
| 2088.875 | `firmware already downloaded status=0x00000003`: **o firmware continuava residente** (o chip não perdeu energia) |
| 2088.877 | `GET_NIC_CAPAB response size error` → `MCU init NIC capability failed error=22` → `hardware init MCU init failed` |
| 2088.932 | `init preinit failed error=35` → `HAL enable done mwx_init=35 flags=0x8803` (UP sem RUNNING). **Fim: nenhuma nova tentativa** |

Leitura:
- A hipótese se confirma no essencial: depois do wake, o `enableAdapter` vindo do airportd roda enquanto a recarga
  de firmware agendada pelo `resume()` está pendente e nunca termina. A conversa com o MCU falha (resposta com
  tamanho errado, `EINVAL`) e a 1.5.0 desiste sem tentar de novo. O resto (airportd insistindo sem resposta no
  pos-sleep.txt) é consequência.
- Correção da hipótese: a 1.5.0 parte do princípio de que a placa perde energia no S3 ("The M.2 card is powered off
  in S3"). **Aqui ela não perde**: `lpctl=0` e `N9_RDY` (status 3) continuam ligados. O `resume()` força um "hard
  reset" desnecessário sobre um firmware vivo e fora de suspensão de HIF.
- `mcu rx bad seq 0` aparece o tempo todo, inclusive em operação normal, então não é sinal da falha.

Como a 2.4.7 trata esse caso [medido no código, `mwx_sys_resume`]: retoma o driver-own, **lê `FW_N9_RDY`; se o
firmware continua residente (o caso daqui), não recarrega**. Faz só o reinit condicional do DMA + `HIF resume` (a
suspensão da 2.4.7 coloca o firmware em HIF suspend do jeito certo). Só recarrega, **de forma síncrona**, se o firmware
sumiu ou algum passo falhou. O `setPowerStateOn` espera o resultado antes de `enableAdapter`, e falhas ficam em
`MTKSysPMFailures`/`MTKSysPMLastError`. Isso ataca exatamente o caminho que falhou aqui. Ainda não é prova em
hardware: a Parte 4 decide.

## Contorno conhecido na 1.5.0 (testado pelo usuário em 2026-12-21, ~16:55)
Depois do wake com o Wi-Fi parado, **desligar e ligar o Wi-Fi recupera a 1.5.0**:
`networksetup -setairportpower en1 off`, alguns segundos, e `networksetup -setairportpower en1 on`
(ou pelo menu do Wi-Fi). Logo depois de ligar, `en1` fica `inactive`; segundos depois passa para `active`.
Leitura [inferido]: o ciclo off/on refaz o `disableAdapter`/`enableAdapter` com a recarga de firmware pendente
já resolvida, então o `preinit` passa. Como base de comparação na Parte 4: a 1.5.0 **não** volta sozinha, mas volta
com off/on em poucos segundos.

## Parte 2.4: backups
- Kext: `~/hackintosh/wifi/backup/AirportMtkWlan-1.5.0-nmx.kext`, root:wheel, 3 arquivos com SHA-256 iguais ao
  instalado (`7c9546fb…` binário, `bee1855b…` Info.plist, `6686de10…` CodeResources), `diff -r` sem diferenças. OK.

## Parte 3: andamento (17:13)
- Kext 2.4.7 em `/Library/Extensions`: root:wheel, binário `0da9ccff…` = pacote oficial, um único AirportMtkWlan.
- `kmutil create` → `~/hackintosh/wifi/AuxKC-com-wifi-2.4.7.kc` (SHA `87d9206d…`, UUID 443C3AF3…): **13 kexts**,
  igual a `kexts-esperados.txt` (NVIDIA, LatSOFAudio, AppleMobileDevice inclusos).
- **Imprevisto:** às **17:12:28**, logo depois do `chown`, o `kernelmanagerd` refez sozinho a AuxKC em uso
  (`/var/db/KernelExtensionManagement/AuxKC/CurrentAuxKC`, `StashedExtensions` com o binário `0da9ccff…`). A AuxKC em
  uso passou de `7a8315b2…` para `06b27512…` (UUID 67520EAE…). Conteúdo: os **mesmos 13 kexts com os mesmos UUIDs**
  da nossa coleção. Ou seja, a troca já foi feita pelo sistema, sem o nosso `.tmp` + `mv`.
- Velocidade de referência da 1.5.0 por `en1`: 202,0 down / 67,3 up Mbit/s (5 GHz ch 48, 80 MHz, 802.11ac).

---

# Parte 4: resultado do teste 1 (2026-12-21, boot 17:25)

Pulamos os comandos 5–7 da Parte 3: a AuxKC em uso já tinha sido refeita pelo kernelmanagerd com os mesmos 13 kexts
e UUIDs (`06b27512…`). Reboot normal.

## Depois do boot
| Item | 2.4.7 | Referência 1.5.0 |
| --- | --- | --- |
| Carregado | `AirportMtkWlan (2.4.7) 017DE19C…` | 1.5.0 `75C1C221…` |
| Resets de BT | não rodaram (sem `MtkBtSubsysReset` / `MtkBtPortResetAttempts`) | não existem na 1.5.0 |
| Bluetooth | On, THIRD_PARTY_DONGLE, USB; JBL Tune 730BT conectou e funcionou. **Versão reportada v9478 c9493** | v9730 c9233 |
| Link | 802.11ax, ch 48, 80 MHz, −26 dBm, 1081–1201 Mbit/s | 802.11ac, 867 |
| Velocidade `en1` | down 181–256 (estável em ~250 depois do wake), up 30–33 | down 202, up 67 (único ponto) |
| Controle `en0` (cabo) agora | down 253–284, up 27,5 | down 268, up 31 |

O upload de ~30 aparece também no cabo, então o limite está na linha ou no servidor nesta hora. Os 67 da 1.5.0 foram uma
medição única. Houve uma medição isolada de 19,9 Mbit/s de download, e as três seguintes deram 250–256.
A mudança no número de versão do BT não tem explicação: os resets estavam desligados, o firmware carregado foi o mesmo
(`BT_RAM_CODE_MT7961_1_2_hdr.bin`) e não há registro dessa versão em boots anteriores. Funcionalmente o BT está normal.

## Sleep (17:36:41 → DarkWake 17:40:46 → sleep 17:41:31 → wake 17:41:47), o mesmo padrão que derrubava a 1.5.0
- **O Wi-Fi voltou sozinho**: `en1` active, 192.168.0.8, ping por `en1` 5/5 (0 % de perda, ~37 ms).
- Contadores: `MTKSysPMSuspends`=2, `MTKSysPMResumes`=2, `MTKSysPMFailures`=0, `MTKSysPMLastError`=0,
  `MTKSysPMFwReloads`=0 (firmware residente, sem recarga), `MTKSysPMDmaReinit`=2, `MTKWakeResumeStatus`=0.
- Log (`mtklog-2.4.7-pos-wake.txt`): `setPowerStateOn` → `HAL enable done mwx_init=0` em ~160 ms → `RUN peer` →
  `LINK_STATE_IS_UP` ~3,4 s depois do wake. Sem erros de MCU.
- Bluetooth depois do wake: On, JBL continuou conectado, resets de BT continuaram sem rodar.

Comparação direta com a 1.5.0 no mesmo cenário: a 1.5.0 ficou com `init preinit failed error=35` e só voltou com off/on.
A 2.4.7 voltou sozinha, sem recarregar firmware, como o código previa (seção C.1).

Veredito provisório: **manter a 2.4.7**. Falta repetir o sleep 1–2 vezes (critério do PARTE4.md) para descartar sorte.

## Parte 4: teste 2 (sleep contínuo de 27 min, 17:47:42 → 18:14:39, sem DarkWake)
- Wi-Fi voltou sozinho: `en1` active, ping 5/5 (~37 ms). `HAL enable done mwx_init=0` ~160 ms depois de
  `setPowerStateOn`, `LINK_STATE_IS_UP` ~2,5 s depois. Log: `mtklog-2.4.7-pos-wake-2.txt`.
- Contadores: Suspends=3, Resumes=3, Failures=0, LastError=0, FwReloads=0, WakeResumeStatus=0.
- Resets de BT: continuam sem rodar. BT: On, THIRD_PARTY_DONGLE, USB, **v9478 c9493** (estável neste boot:
  igual depois do boot, do sleep 1 e do sleep 2). JBL aparece "Not Connected" depois de 27 min (ele estava conectado
  no sleep 1; o fone provavelmente se desligou sozinho, falta confirmar reconectando).
- Velocidade `en1`: 195–244 down / 29–31 up; 802.11ax, 1201 Mbit/s, −27 dBm.

## Veredito final: **manter a 2.4.7** (só Wi-Fi, Sequoia, com `-mtknobtsubsysreset -mtkbtportresetoff`)
Corrige o problema do sleep (2 de 2 wakes, incluindo o padrão com DarkWake que derrubava a 1.5.0), sem recarga de
firmware e sem falhas. O Bluetooth continua funcionando e a velocidade ficou igual ou melhor (link Wi-Fi 6).
Ressalvas: (1) a versão de BT reportada mudou para v9478 c9493 sem causa identificada, mas sem efeito prático;
(2) amostra de 2 sleeps. Se o Wi-Fi falhar num wake futuro, capturar `mtklog.sh` e o ioreg `MTKSysPM*` antes de
qualquer off/on. A base estável e a volta estão no `DESFAZER.md`.

## Backup da base estável (19:04–19:06)
- `backup/estavel-2.4.7/AirportMtkWlan-2.4.7.kext`: root:wheel, binário `0da9ccff…5d3398`, Info.plist `204ae8cf…aa574a`,
  `diff -r` igual ao instalado.
- `backup/estavel-2.4.7/AuxKC-estavel-wifi-2.4.7.kc`: root:wheel 644, SHA-256
  `06b27512715986731c0bfe3cd2b441f7203586e2c49adbfb4815ae4a849290fe`, `cmp` idêntico à AuxKC em uso, 13 kexts
  (`kexts-esperados.txt`), AirportMtkWlan 2.4.7 `017DE19C…`.
