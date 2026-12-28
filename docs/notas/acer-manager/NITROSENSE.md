# NitroSense 5.2.84 (Windows): o que acontece ao trocar o modo

Análise estática, somente leitura. Alvo: Acer Nitro ANV15-51.
Pacote: `/home/lucasr/Downloads/NitroSense_Acer_5.2.84_W11x64`.
Nada foi executado. Strings e código dos binários foram tratados como dados.

Legenda de confiança: ALTA (visto no código/AML), MÉDIA (inferido), BAIXA (hipótese).

## Resumo

- Trocar o modo faz **uma única chamada WMI**: `SetGamingMiscSetting`
  (WMBH método `0x16`, buffer `{0x0B, modo, 0,0,0,0,0,0}`). ALTA.
- Não existe chamada extra de WMI para PL1. Não há `SetGamingProfileConfiguration`
  na troca de modo. ALTA.
- Junto com isso, o serviço ajusta o overclock da GPU NVIDIA via NvAPI (não é CPU). ALTA.
- NitroSense **não** mexe em plano de energia do Windows, DPTF/DTT, MSR ou MMIO
  para este modelo. ALTA.
- O que muda PL1 no Windows é o **AML + driver Intel DTT**: o método `0x16`
  faz `Notify(\_SB.IETM, 0x88)` com `ODV0` novo. Quem aplica o PL1 é o driver DTT.
  No macOS não há esse driver. MÉDIA (o AML é visto; o efeito do DTT é inferido).
- Ao ligar/desligar o carregador, o NitroSense **reenvia o modo** com a mesma
  chamada. ALTA.

## 1. Sequência de chamadas ao trocar o modo

### Cadeia de componentes

1. UI Electron (`NitroSense.exe`, `app.asar`, `dist/widgets/main/main.*.js`) chama
   `operatingMode.setMode()`.
2. Vai por WebSocket/pipe até `AcerAgentService.exe` e depois ao
   `AcerHardwareService.exe` (`AgentService/driver/x64`).
3. O comando é `kSvcCmdSetOperationMode`
   (string UTF-16 no arquivo, offset 204136 = VA `0x140033168`).
4. Handler `treadstone::TsClientCommandProcessor::set_operation_mode`
   em VA `0x14000cee0`.

### O que o handler faz (disassembly, `llvm-objdump`)

- `0x14000cf2f`: lê o modo (u32) do pedido em `edi`.
- `0x14000cffd-0x14000d006`: `rsi = (modo << 8) | 0x0B`.
- `0x14000d03e`: chama `0x140024ef0` com esse valor.
  Esse wrapper usa WMI `ROOT\WMI`, classe `AcerGamingFunction`,
  método **`SetGamingMiscSetting`** (string em `0x140039d60`).
  O parâmetro é `VT_UI8` (`mov eax,0x15`), entrada `gmInput`, saída `gmOutput`.
- Log: `WMI SetGamingMiscSettingFunction input: 0x%I64X` (`0x140033250`).
- `0x14000d0d3`: chama `0x14000d160`, ajuste de overclock da GPU NVIDIA
  (log `GPU Quiet/Default/Extreme/Turbo overclock frequency`; ver `Nitro ANV15-51.ini`,
  seção `[OC_GPU]`, GPU `10DE:25AC/25AD/28A1`). Mapa: Quiet/Eco = 0, Default = 1,
  Extreme = 2, Turbo = 3. Isto é GPU, não CPU PL1.

Só existe essa chamada WMI no caminho. Nenhum `SetGamingProfile`,
nenhum `SetGamingFan*`, nenhuma escrita de EC. ALTA.

### Valores (enum JS `OPERATING_MODE`, `app.asar` `main.js` offset ~35175)

| Modo NitroSense | Valor | Entrada u64 para WMBH 0x16 | Buffer |
|---|---|---|---|
| Quiet | 0 | `0x000B` | `{0B,00,...}` |
| Default (Balanced) | 1 | `0x010B` | `{0B,01,...}` |
| Extreme (Performance) | 4 | `0x040B` | `{0B,04,0,0,0,0,0,0}` |
| Turbo | 5 | `0x050B` | `{0B,05,...}` |
| Eco | 6 | `0x060B` | `{0B,06,...}` |

Isso bate com o Linuwu Sense (`ACER_WMID_SET_GAMING_MISC_SETTING_METHODID 22`
= `0x16`, `src/Linuwu-Sense/src/linuwu_sense.c` linha 86). ALTA.

### IDs de método (Linuwu Sense x Case do WMBH em `acpi/SSDT10.dsl`)

| Nome WMI | ID | Case no AML | O que o Case faz |
|---|---|---|---|
| SetGamingProfile(Configuration) | 1 | linha 4435 | só `WSMI(Arg1,Arg2)` e retorna `WMIB` |
| SetGamingLED | 2 | 4441 | idem |
| GetGamingSysInfo | 5 | 4400-4430 (ramo `If Arg1==5`) | lê EC (`GGSI`) |
| SetGamingFanBehavior | 14 (0x0E) | 4507 | WSMI |
| SetGamingFanSpeed | 16 (0x10) | 4519 | WSMI |
| **SetGamingMiscSetting** | **22 (0x16)** | **4555** | WSMI + DPTF/IETM + NPCF |
| GetGamingMiscSetting | 23 (0x17) | 4628 | WSMI (leitura) |

Pergunta: qual o ID de `SetGamingProfileConfiguration` e o que o AML faz?

- ID = **1**. O Case 1 chama `WSMI` (que grava `MTID` e `WMIB` e dispara SW SMI `0xD0`,
  AML linhas 2077-2082) e retorna. Não há DPTF nem NPCF. ALTA.
- No NitroSense é só um repasse genérico:
  `kSvcCmdWMISetGamingProfileConfiguration` (handler VA `0x14000e100`, wrapper
  `0x140023930`, método WMI string `SetGamingProfile`). A UI JS não o usa na troca
  de modo (nenhuma referência nos bundles). ALTA.
- No Linuwu Sense o método 1 é usado para "LCD override" com entrada `0x10` /
  `0x1000000000010` (`linuwu_sense.c` linha 4173). Então o layout de perfil
  parece ser de recurso de painel, não de modo de energia. MÉDIA.
- Entrada que selecionaria Performance via método 1: **desconhecida**. Nada no
  pacote indica isso. BAIXA.

### O que o AML do Case 0x16 faz (já visto por você, resumo)

- `WSMI` -> SMI `0xD0` (BIOS/SMM, caixa preta aqui).
- Se `DPTF == 1` e `Arg2[0] == 0x0B`: `ODV0` = 1 (quiet 0), 0 (balanced 1),
  2 (perf 4), 4 (eco 6); depois `Notify(\_SB.IETM, 0x88)`.
  **Turbo (5) não tem ramo**: `ODV0` fica como estava. ALTA.
- Se `NPCS == 1`: ajusta `NPCF.AMAT/ATPP/ACBT/NVWM` por modo e notifica
  `NPCF` 0xC0 e 0xC1 (limites de potência da GPU / Dynamic Boost). Turbo também
  sem ramo. ALTA.
- `ODVP` em `SSDT1.dsl` linha 478 devolve `ODV0..ODV5` para o DTT.

## 2. Plano de energia, DPTF/DTT, PL1, MSR/MMIO

Plano de energia / overlay do Windows:

- `AcerHardwareService.exe`, `AcerAgentService.exe`, `AcerCentralService.exe`,
  `AcerSys*Service.exe`, `xsense_native.node` e os bundles JS: **sem**
  `PowerSetActiveScheme`, `PowerSetActiveOverlayScheme`, `powercfg`,
  GUID `ded574b5-...`. ALTA.
- `AcerQAAgent/AcerQAAgent.exe` (Acer Quick Access) **tem**
  `PowerSetActiveScheme`, `PowerSetActiveOverlayScheme`, `PowerGetEffectiveOverlayScheme`,
  `PowerWriteACValueIndex` e o GUID `ded574b5-45a0-4f42-8737-46345c09c238`.
  Mas ele usa `AcerHID2025::SetTargetSystemUsageMode` (modelos HID: Swift/Vero)
  e nada indica que seja usado no ANV15-51 (WMI). `AcerCCAgent.exe` também tem
  `PowerSetActiveScheme`. MÉDIA: não confirmei se o instalador copia o QAAgent
  para a Nitro. Não é o caminho da troca de modo no NitroSense (que é WMI).

DPTF/DTT direto:

- Nenhuma string `DPTF`/`DTT`/`esif` nos serviços. NitroSense não fala com o
  DTT. O elo é só o AML (`Notify IETM 0x88`). ALTA.

PL1 / MSR / MMIO / inpoutx64:

- `inpoutx64.dll` (`AgentService/driver/x64`) só é referenciada por `OpenRGB.exe`
  (RGB). Nenhum serviço de modo a importa. Não há string `MSR`/`PL1`. ALTA.
- No DSDT: `OperationRegion CPWR` em `GMHB()+0x5000`, campo `PPL1` em
  offset `0x9A0` (15 bits), `PL1E` (bit 15) e `CLP1` (bit 16); unidade em `PWRU`
  (`0x938`). Métodos `SPL1`/`RPL1` (`DSDT.dsl` linhas 29476/29504) gravam PL1
  com `PLVL`; só são chamados por `GUAM` (modo ocioso/standby, `PLCS`).
  Não são chamados na troca de modo. ALTA.

## 3. ADAPTOR_CHANGED / GetACStatus / check_battery_boost

No serviço (`AcerHardwareService.exe`):

- Um loop de mensagens de janela/WMI (função em `0x140016c40`...`0x140017362`)
  trata eventos: `Turbo_Key Triggered.`, `Check ACStatus and Battery boost`
  (`0x140037760`), `WmiEvent::Battery_Boost: %u`.
- `OperatingAction::GetACStatus` (`0x140016790`) lê pelo WMI `APGeAction.GetFunction`
  (`0x1400234f0`). `OperatingAction::check_battery_boost` (`0x140016a00`) usa
  `GetGamingSysInfo` (método 5, `0x140024040`). `GetOperatingMode` (`0x140016650`)
  usa `GetGamingMiscSetting` com índice `0x0B` (`0x140025110`).
- Tudo isso é **leitura**. O serviço apenas empurra o evento ao agente
  (`kAgtAdaptorChagned`, `kAgtBatteryBoostChanged`, log `Current OP mode = %d,
  Enabled = %d, Turbo key = %d`). ALTA.

Na UI (`main.ce24a9a875916226.js`, offsets ~1555524 a ~1573449):

- `ADAPTOR_CHANGED` -> `OnAdaptorChanged`.
- Sem carregador: `ACLock` -> `LockMode(AdaptorChange, dcMode, opMode)` ->
  `SetMode(...)`. Usa `dcMode` do perfil (padrão `DEFAULT`, ou `ECO`) ou `DEFAULT`.
- Com carregador: `UnlockMode(AdaptorChange)` -> `SetMode(None, CurrentProfile.opMode)`.
  Ou seja, **reenvia o modo do perfil** (por exemplo Extreme=4) via `SetOperationMode`
  (a mesma chamada WMBH 0x16). ALTA.
- `BATTERY_BOOST` faz algo parecido, forçando `DEFAULT` com bateria baixa.

Conclusão: ao recolocar o carregador, o NitroSense envia de novo `0x040B`.
Não há chamada especial. O efeito no PL1 vem do evento de AC (EC/BIOS) e/ou do DTT,
não de uma chamada WMI diferente. MÉDIA.

## 4. Candidatos de teste no macOS (pelo WMBH)

Caminho: `\_SB.PC00.WMID.WMBH` com 3 argumentos: instância (`0`), ID do método,
buffer de 8 bytes.

Hipótese central: o PL1 só é reprogramado por **BIOS/EC no evento de AC** ou
pelo **driver DTT** (via `Notify IETM 0x88` + `ODVP`). Sem DTT no macOS, o AML
sozinho não escreve PL1. BAIXA/MÉDIA.

Ranking:

1. **Alternar o modo**: `WMBH(0, 0x16, {0x0B,0x00,...})` e depois
   `WMBH(0, 0x16, {0x0B,0x04,...})` (ou 0x01 e depois 0x04). Mesma chamada do
   NitroSense. Força `ODV0` a mudar de valor e dispara o SMI duas vezes. Risco baixo.
   Pode fazer o SMM recalcular PL1 se ele só reage a mudança. Já é a chamada que
   você usa; só falta variar o estado.
2. **Ler antes e depois**: `WMBH(0, 0x17, {0x0B,0,...})` (GetGamingMiscSetting) para
   confirmar o modo, e `WMBH(0, 5, {0x00/0x01/0x02,...})` (GetGamingSysInfo, só
   leitura via `GGSI`) para ver se o EC reporta limite/estado. Seguro. Não muda PL1,
   mas mostra se o EC já "acha" que está em Performance.
3. **Escrever PL1 direto no MMIO** (fora do WMBH): `MCHBAR + 0x59A0` (campo `PPL1`
   15 bits; unidade de `PWRU` em `+0x5938`; `PL1E` bit 15) com leitura/validação.
   É o lever real do DSDT (`CPWR`). Pode ser sobrescrito depois pelo EC/BIOS no
   próximo evento de AC. Não é WMI, mas é a única escrita de PL1 vista.
4. **SetGamingProfile (método 1)**: `WMBH(0, 0x01, ...)` só com a entrada
   conhecida `0x10` / `0x1000000000010` (LCD override do Linuwu). Não há prova de
   que mude PL1. Só vale como teste exploratório; prefira não usar valores
   inventados.

NÃO usar:

- `WMBH` método `0x0E` (SetGamingFanBehavior) e `0x10` (SetGamingFanSpeed):
  controle de ventoinha via SMI/EC.
- Qualquer escrita direta no EC (`\_SB.PC00.LPCB.EC0.*`, `EC6E`, `FANT`, portas
  `0x62/0x66`). O `_Q29`/`_QC8` só notificam, mas escrever no EC pode travar ventoinha.
- `\SPL1()` / `\RPL1()` do DSDT: usam `PLVL`/`PLSV` do modo ocioso; podem deixar
  PL1 preso em valor errado.
- Valores desconhecidos em `0x01`/`0x02` (LED/perfil) e em `0x16` com índice
  diferente de `0x0B` (outros índices de "misc" não mapeados).
- Turbo (`0x05`): o AML não atualiza `ODV0` nem `NPCF` para ele neste SSDT.

## Limites desta análise

- O corpo do SMI `0xD0` (SMM do BIOS) não está nos arquivos. Não dá para dizer
  se o SMM escreve PL1. Essa é a lacuna principal.
- O comportamento do EC no evento de AC (PL1 via PECI/EC) é inferência.
- Não extraí o `NitroSenseConfig.msi` nem verifiquei se o `AcerQAAgent` é instalado
  em modelos Nitro WMI.
