# PL1 no macOS: o que o evento do carregador faz (ANV15-51, BIOS Insyde V1.60)

As primeiras seções registram hipóteses anteriores aos testes. A Rodada 3 confronta essas hipóteses com o PL1 MMIO medido no Sequoia.

## 1. O que roda quando o carregador entra ou sai

| Evento | Onde | O que faz |
|---|---|---|
| `_Q20` (EC, aviso de bateria/carregador) | `DSDT.dsl:28538` | Se o EC marcou mudança de carregador (`ECEV & 0x02`): `Notify (ACAD, Zero)` e chama `AINH ()`. |
| `AINH` | `DSDT.dsl:28854` | **Vazio.** Não faz nada. |
| `_Q29` (EC) | `DSDT.dsl:28566` | Lê `ACDF` e chama `_QC8` (carregador ligado) ou `_QC9` (desligado). |
| `_QC8` / `_QC9` | `DSDT.dsl:28692` e `:28716` | Só avisam a RTX (`Notify (PEG0.PEGP, 0xD1…)`, limite de energia da GPU pelo NVIDIA) e `Notify (\_TZ.TZ01, 0x80)`. |
| `ACAD._PSR` | `DSDT.dsl:52010` | Lê `ACDF`, grava `PWRS` e devolve 0/1. Nada de SMI nem PL1. |

Nenhuma dessas rotinas chama `WSMI`, escreve PL1 (MMIO ou MSR), mexe em `PPCC` ou avisa o `IETM`.
**Conclusão:** o PL1 que muda ao tirar e pôr o carregador é reprogramado pelo **firmware do EC/BIOS (SMM), fora do ACPI**.
Não existe um método ACPI de "evento de carregador" para o kext chamar. E chamar o `Notify (ACAD)` ou o
`_Q20` à mão faria o macOS reler o carregador sem ganho nenhum, porque essas rotinas não tocam no PL1.

## 2. O caminho do WMBH 0x16

`SSDT10.dsl:4555` (`Case (0x16)` dentro do `WMBH`):
1. `WSMI (Arg1, Arg2)` → grava `MTID`/`WMIB` e dispara a SMI 0xD0 (`SSDT10.dsl:2077`). **Quem reprograma o PL1 é
   esse handler de SMM**, invisível no ACPI.
2. Se `DPTF == 1`: grava `ODV0` e faz `Notify (\_SB.IETM, 0x88)`. No macOS não há driver DPTF, então esse
   aviso é ignorado. Não muda o PL1 por si só.
3. Ajusta o orçamento da RTX (`NPCF`).

O AML **não** compara com o modo atual: a SMI é disparada sempre. Se o handler de SMM ignora um pedido igual
ao modo já guardado no EC (`CAUM` = 4), isso não aparece no ACPI.

## 3. Por que um boot dá 30–34 W e outro ~25 W com o mesmo `_UID` = 15

O `_INI` da SSDT roda muito cedo. A hipótese mais provável é uma corrida: o firmware ou o EC regrava o PL1
de 25 W depois da nossa chamada (inicialização tardia do EC, ou o modo já estar em 4 e o SMM não refazer o
trabalho). O evento do carregador força o SMM a reaplicar o PL1 do modo guardado, e por isso sobe.

## 4. O que o kext testa (etapa 2)

- `sysctl kern.acernitro.perf=1`: chama de novo `WMBH(0, 0x16, {0x0B, 0x04, 0…})`, bem depois do boot.
  Testa a hipótese da corrida.
- `sysctl kern.acernitro.perf=2`: alternativa, se o 1 não subir a potência. Pede `balanced` (`{0x0B, 0x01}`),
  espera 500 ms e pede `performance` (`{0x0B, 0x04}`). Força uma troca real de modo, para o SMM não
  ignorar o pedido por já estar em 4. Os dois valores são os mesmos que o Linuwu Sense manda.

Nenhum dos dois mexe em ventoinha (0x0E/0x10), escreve no EC ou finge evento de carregador.

## 5. Pacote do NitroSense (Windows)

O `AcerHardwareService.exe` tem `SetGamingMiscSetting` (o 0x16) e `SetGamingProfileConfiguration`, e trata
o evento `ADAPTOR_CHANGED`. O `Nitro ANV15-51.ini` só traz o overclock da RTX por modo. A análise detalhada
desse pacote ficou incompleta: o Codex atingiu o limite de uso.

## Rodada 2

O teste no Sequoia deu retorno zero para `perf=1/2` e `mode=4`. Sob carga, foram cerca de 25 W, ou 19 W durante a carga da bateria. Reconectar a fonte elevou o consumo para 31–35 W. No Linux, o usuário mediu o **limite** MMIO passar de 25 para 55 W. Consumo e limite são medidas diferentes. As conclusões abaixo atualizam as hipóteses da primeira rodada.

### 1. O que a escrita em platform_profile faz

Nesta subseção, as linhas de Linuwu são de `src/Linuwu-Sense/src/linuwu_sense.c`. O fonte do DKMS em `/usr/src/linuwu-sense-1.0/src/` tem o mesmo SHA-256. O módulo carregado e o módulo em disco têm o mesmo `srcversion`. O único provedor observado em `/sys/class/platform-profile/*/name` foi `acer-wmi`. É o nome registrado pelo próprio Linuwu, sem uma segunda chamada ao driver Acer nativo (linhas 2874 e 2887). O DMI do ANV15-51 usa `quirk_acer_nitro` (669, 864). A escrita em janela EC seguida de `_Q30` pertence ao quirk do **ANV15-52** (694, 873, 2680). Neste Linux, os parâmetros de override `predator_v4` e `nitro_v4` estão desativados.

Ordem para `balanced-performance`, com carregador, no caminho de sucesso. **Certeza alta** para o código. A consulta de alimentação usada naquela medição não foi rastreada.

1. O núcleo interpreta o nome, serializa a operação, verifica as escolhas anunciadas e chama o setter do provedor. A interface define os callbacks em `/usr/src/linux-cachyos/include/linux/platform_profile.h:33`. O `vmlinux` local 7.3.8 mostra em `platform_profile_store+0x1a5` a chamada indireta. Após sucesso, há `sysfs_notify` por dispositivo e `KOBJ_CHANGE` (+0x1bf, +0x1cf). Ao final há aviso no atributo global (+0x120). Esses avisos permitem releitura por clientes. O núcleo não insere um getter WMI nessa escrita.
2. Linuwu consulta `power_supply_is_system_supplied()`. Só se o resultado for negativo faz `WMBH(0, 0x05, u64 0x02)` para consultar a fonte. Um retorno em bateria bloqueia quiet, balanced-performance e performance (2081, 2749). No fork `src/Div-Linuwu-Sense/src/linuwu_sense.c:2337`, a consulta WMI é incondicional. Ela lê o estado via `GGSI` (`acpi/SSDT10.dsl:4421`).
3. O perfil solicitado vira 4 (1275, 2774). Segue **uma escrita**, `WMBH(0, 0x16, 0B 04 00 00 00 00 00 00)`, GUID4, instância zero, entrada u64 little-endian (116, 2003, 2186, 2790). Linuwu verifica o status ACPI e os oito bits baixos da resposta. Se aplicável, atualiza o último perfil não turbo em RAM (2794). Para quiet, balanced, turbo e eco, o segundo byte é respectivamente 0, 1, 5 e 6, conforme os perfis anunciados. Apenas quiet/eco chamam antes o automático de ventoinha, `WMBH(0, 0x0E, u64 0x410009)` (2759, 3846).
4. A descoberta de perfis chama `GetGamingMiscSetting` no probe, entrada **u32** 0x0A. Uma leitura do perfil usa o mesmo método 0x17, entrada u32 0x0B e saída com valor nos bits 15:8 (2036, 2214, 2715, 2818). Nem a leitura nem o probe são etapas obrigatórias do setter. O botão turbo tem fluxo próprio, inclusive LED/overclock e notificação do perfil (2480, 2975, 3036, 3324). O evento AC tem fluxo separado de salvamento/restauração, condicionado a capacidades (3331, 4044). `SetGamingProfileConfiguration` aparece em outro controle (4173). Nenhum deles é o passo seguinte a 0x16. O Windows também usa 0x16 para o modo (`NITROSENSE.md:43`).

No macOS, `SMCAcerNitro/SMCAcerNitro.cpp:129` monta instância zero, ID e buffer de oito bytes. `mode=4` monta 0x040B e guarda o modo se a avaliação ACPI funcionar (318, 351). `perf=1` envia 0x040B. `perf=2` envia 0x010B, aguarda 500 ms e envia 0x040B mesmo se a primeira chamada falhar (496). O kext não faz a trava de alimentação de Linuwu. O status do último firmware fica disponível em `perf`; a leitura de `mode` devolve o cache. O sucesso da escrita sysctl, sozinho, não confirma a resposta do firmware nem o PL1. Não foi identificada outra escrita documentada para elevar o teto.

### 2. OSYS e o alcance de XOSI

**Alta no AML. Baixa para a hipótese de SMM.** OSYS ocupa os primeiros 16 bits da GNVS em SystemMemory, endereço 0x358F9018 (`acpi/DSDT.dsl:1173`). O firmware pode ler essa memória em SMM. O AML não mostra o código do SMI nem prova essa leitura. O _INI de _SB começa na linha 29618. Inicializa OSYS com 0x03E8. A consulta Linux mantém esse valor e marca LINX. As consultas Windows seguintes são independentes. A última verdadeira prevalece (29668, 29686, 29732). Com o comportamento de _OSI descrito, espera-se 0x07DF no Linux e 0x03E8 no Darwin. Não há teste de Darwin nem Windows 2022 nesse cálculo. Há outra consulta, sobre Processor Aggregator Device, na linha 33752.

WMBH, WSMI, a condição DPTF e ODVP não consultam OSYS diretamente (`acpi/SSDT10.dsl:2077`, `:4555`, `acpi/SSDT1.dsl:356`, `:478`). Não há método com o nome literal PNOT nos DSL. Há **Adapter Power State Notification** no _DSM gráfico (`acpi/SSDT5.dsl:2786`). É uma ligação indireta concreta com GUAM. O decompilador declara OSYS externo no escopo GFX0 (`acpi/SSDT5.dsl:31`). A referência no método é relativa. A resolução depende do namespace carregado.

| Área | Efeito que o AML permite identificar |
|---|---|
| CPU e sleep | OSYS >= 0x07DF habilita caminhos de carga de tabelas HWP, sujeitos a CFGD e capacidades negociadas (`acpi/SSDT3.dsl:445`, `:567`). Muda a visibilidade e restrições do PEP de Modern Standby, inclusive para CNVW (`acpi/DSDT.dsl:40654`, `:40881`, `:41342`). Pode mudar consumo e retomada. |
| Gráficos, tela e PCIe | Com S0ID=1, os ramos gráficos abaixo de 0x07DF podem entrar/sair de GUAM (`acpi/SSDT5.dsl:2379`, `:2787`). Os recursos de energia PCIe com GPU comparam OSYS com 0x07D9 (`acpi/SSDT18.dsl:84`, `:134`, `:229`, `:279`, `:374`, `:424`). Tanto 0x03E8 quanto 0x07DF passam nessa comparação. Testar brilho e tela depois do sleep. Os métodos de brilho estão em `acpi/SSDT5.dsl:1623` e `:1818`. |
| USB | P_CS consulta XHCI.DUAM especificamente em 0x07DC (`acpi/DSDT.dsl:29581`). Esse ramo permanece falso nos dois valores do teste. O caminho de standby ainda pode mudar o comportamento de wake. |
| Touchpad, GPIO, EC e bateria | O touchpad escolhe endereço e HID por TPVD/TPID. Usa I2C0 e interrupção GPIO (`acpi/DSDT.dsl:52626`, `:52648`). Nenhuma comparação direta com OSYS nesse _INI, no GPI0 (:11332), nos eventos de alimentação (:28538, :28566) ou no BAT1 (:52052). Conferir touchpad/IRQ após wake, USB, carga e ventilação. O risco indireto vem das transições de energia e do firmware opaco. |

A EFI B redireciona **apenas** a chamada com a string Windows 2015 nessa DSDT. Sob Darwin, XOSI devolve verdadeiro. Nos demais sistemas, delega à _OSI original (`acerperf/SSDT-XOSI-2015.dsl:3`). O patch exige DSDT, OEM Table ID ACRPRDCT, comprimento 229081 e uma ocorrência. A EFI A conserva o comportamento original. O campo OSYS continua global na B. Escrevê-lo só depois do _INI deixaria consumidores precoces e tardios com valores distintos. Mesmo uma melhora na B não distinguiria uma leitura pelo SMM de uma mudança nos caminhos AML/HWP.

### 3. Onde PL1 pode mudar

**Alta para endereços e chamadas. Baixa para a autoria da mudança medida.** MC descreve o PCI 00:00.0, bit de enable em 0x48 e campo MHBR a partir do bit 15 (`acpi/DSDT.dsl:4887`). GMHB reconstrói a base (:5119). CPWR cobre uma página a partir de MCHBAR+0x5000 (:29461). PWRU está em +0x5938. PPL1 está nos bits 14:0 de +0x59A0, seguido de enable e clamp. O DWORD em +0x59A4 é a metade PL2 do registrador de limite de pacote. Os bytes EC chamados PL1H/L e PL2H/L (:28021) são outra região.

SPL1 salva valor, enable e clamp, calcula o limite com PLVL e escreve PPL1. RPL1 restaura os campos (:29476, :29504). GUAM(1/0) os chama conforme transição de GLCK e PLCS (:29514, :29535, :29557). Há chamadores no _DSM de standby (:41392, :41445), e no gráfico, inclusive na notificação de fonte. WMBH 0x16 chama WSMI, que grava MTID/WMIB e dispara a SMI 0xD0. Para índice 0x0B e modo 4, com DPTF ativo, define ODV0=2 e notifica IETM com 0x88. Com NPCS ativo, ajusta o orçamento da GPU e notifica NPCF com 0xC0/0xC1 (`acpi/SSDT10.dsl:4384`, `:4555`, `:4621`). Nessas instruções não há escrita em PPL1.

ODVP publica ODV0. PPCC monta/devolve NPCC com capacidades para o consumidor térmico. A segunda CPWR fornece unidades e dados de TDP configurável (`acpi/SSDT1.dsl:478`, `:553`, `:606`). GDDV é outro método, com efeitos no EC (:2440). O setter não o chama. No módulo local `int3400_thermal.ko`, o ramo 0x88 de `int3400_notify+0x3b` chama `evaluate_odvp` e emite uevent. Esse ramo não programa PL1 diretamente. Ver `processor_thermal_*` e `intel-rapl-mmio` carregados confirma interfaces disponíveis. Não identifica quem escreveu os 55 W. Confirmamos por leitura, em balanced, 55 W MSR e 25 W MMIO no Linux.

A reconexão muda o estado elétrico. _Q20 notifica ACAD e bateria; AINH está vazio. _Q29 despacha para _QC8/_QC9, que notificam GPU e zona térmica. _PSR lê ACDF e atualiza PWRS (`acpi/DSDT.dsl:28538`, `:28566`, `:28692`, `:28716`, `:28854`, `:52010`). Essas rotinas não escrevem PL1. Uma reação interna EC/BIOS/SMM, um consumidor da notificação ou outro orçamento durante a carga explicam o comportamento. No caminho gráfico, GUAM pode restaurar um valor salvo se as condições forem satisfeitas. Não há evidência de qual deles executou no Sequoia. A potência de 31–35 W, isolada, também não prova que PL1 foi reprogramado.

### 4. XCPM no Sequoia

**Hipótese plausível para o MSR. Autoria do MMIO indeterminada.** A base declara MacBookPro16,1 em `EFI/OC/config.plist:1122`. A SSDT do projeto injeta plugin-type em CP00 (`~/Documentos/Acer-Nitro-V15-ANV15-51-Hackintosh/acpi/SSDT-PLUG-ALT.dsl:43`). O perfil da máquina e seus frequency vectors podem influenciar desempenho e frequência. A seleção de vetores não demonstra uma escrita de 25 W no MSR 0x610, muito menos em MCHBAR+0x59A0. XCPM, firmware e outros consumidores da política de energia são candidatos. Há ainda limites térmicos, elétricos e de alimentação.

Verificar `sysctl machdep.xcpm.mode` e `ioreg -r -c X86PlatformPlugin -l`. Registrar os quatro limites no boot, imediatamente após a troca, durante os 90 s de carga, na reconexão e após wake. Se o valor subir e voltar a 25 W, o intervalo identifica uma reaplicação. Identificar o escritor exigiria observação do caminho de escrita ou comparação controlada de política com a mesma fonte, temperatura e estado de carga. Um snapshot ou a presença do plugin é insuficiente. O procedimento está na etapa 4 de `TESTE-MAC.md`.

## Rodada 3

**Resultado no Sequoia.** Com os mesmos 12 processos `yes`, o pacote ficou em 11–13 W na bateria. Na primeira conexão, a 96% e carregando, ficou em 23,5 W. Pedir o modo 4 já ativo manteve 23,5 W. Reconectar levou a 34,5 W sustentados, ainda carregando a 97%. Também houve boot preso em 19,6 W. O PL1 MMIO observado ficou em 55 W em todos os estados. **Certeza alta** de que a mudança de patamar observada não depende de mudar esse registrador ou de a bateria parar de carregar. Falta medir a corrente destinada à bateria para excluir uma redistribuição do orçamento. Os ~39 W em balanced-performance são uma referência separada do Linux.

**Referência local de unidade.** Neste Linux, `intel-rapl:0/constraint_2_name` em `/sys/class/powercap` devolveu `peak_power`, com `constraint_2_power_limit_uw=160000000` (160 W). O domínio `intel-rapl:1/name` devolveu `psys`, com os dois limites em 0 µW. São leituras pontuais do Linux, sem captura concomitante no Sequoia e sem medição dos bits de enable. A decodificação está em `SMCAcerNitro/SMCAcerNitro.cpp:588`.

### O caminho do evento

| Certeza | Origem | O que acontece neste firmware |
|---|---|---|
| Alta | `acpi/DSDT.dsl:28538`, `:28782`, `:28827` | _Q20 exige SMST bit 6 e SMAA=0x14. SELE recalcula ECEV a partir de BATD e do estado anterior BATO. O teste dos bits 7:6 alimenta ECEV bit 1. Outro teste alimenta o bit 6. O AML decompilado mostra complemento bit a bit em `~(a == b)`. |
| Alta | `acpi/DSDT.dsl:28546`, `:28558`, `:28850` | Conforme ECEV, envia BAT1/0x81 (informação) e ACAD/0 (Bus Check). BINH e AINH são vazios. Invalida RCAP, envia BAT1/0x80 (estado), atualiza BATO e limpa o bit 6 de SMST **na ERAM +0x19**. Repetir _Q20 poderia consumir um evento real. |
| Alta | `acpi/DSDT.dsl:28566`, `:28692`, `:28716`, `:52465` | _Q29 lê ACDF e escolhe _QC8 ou _QC9. Ambos enviam TZ01/0x80. Para NVIDIA e VRDY=0xAA também enviam PEGP/0xD1 ou 0xD0+DGDX. TZ01._TMP lê CTMP. Nenhuma dessas rotinas programa diretamente um limite de CPU. Um consumidor NVIDIA tem um caminho separado de orçamento que escreve DP1/DP2 no EC (`acpi/SSDT14.dsl:1333`). |
| Alta | `acpi/DSDT.dsl:51982`, `:52010`, `:52034`, `:1186` | ACAD._PSR guarda o antigo ACST em ACWT, consulta ACDF quando ECOK e fora da simulação, atualiza ACST e PWRS na GNVS. Na tomada zera BAT1.BCRI. ACWT é um nome AML com estado anterior 0/1. Não mede potência nem implementa debounce. |
| Alta para offsets | `acpi/DSDT.dsl:28016`, `:28040`, `:28067`, `:28130`, `:28134`, `:52401`; `acpi/SSDT10.dsl:2021` | ACDF indica presença. BTST é a outra visão da fonte, consultada pelo GGSI. ACTP é um byte sem decodificação identificada. MBPC indica carga segundo _BST, MBDX descarga, MFCF tem prioridade. B1ST (+0x75), B1CC/B1CV (+0xE0/+0xE2) são palavras declaradas, sem uso que confirme estado, escala ou potência do adaptador (`acpi/DSDT.dsl:28151`, `:28187`). Não atribuímos watts a esses nomes. |
| Alta para o mapa | `acpi/DSDT.dsl:28196`, `:28208` | TCP1, TCP2 e PPPT pertencem a outra região, EUBC em 0xFE708B00. Não há ADPW, ADPT, CHGC, CHGV nem campo PSYS nomeado em ERAM. PL1H/L e PL2H/L em +0x14–17 são bytes do EC, sem vínculo demonstrado com a potência nominal da fonte. |

### DPTF e autoria do limite

- **Alta para o AML.** IETM._STA depende de DPTF **e** IN34. A SSDT declara TPWR externo e sabe gerar seu HID. O conjunto de DSL não define o dispositivo TPWR nem um método PSRC. Também não define ARTG, TRTG, _ART, _TRT, ICCM, PBOK ou RBHF. Não há cadeia demonstrada de leitura da fonte, validação de orçamento ou escrita de ICCMax com esses nomes. Ver `acpi/SSDT1.dsl:109`, `:241`, `:310`, `:354`. O método de fonte concretamente disponível é ACAD._PSR.
- **Alta para os dados.** TCPU.PPCC consulta CBMI/CLVL e usa XPCC para guardar a inicialização. CPL0/1/2 montam NPCC com faixas de potência, janelas e passo. A consulta não instala o valor corrente de PL1. **Não invocar como leitura passiva:** CPNU contém `PWRU--`; PWRU está na região MMIO CPWR. O ramo só roda em determinadas condições (`acpi/SSDT1.dsl:553`, `:606`, `:643`, `:671`, `:697`). O efeito de hardware dessa escrita depende do registrador.
- **Alta para o conteúdo estático.** PSVT também é um byte GNVS declarado externo. Separadamente, os 11 blocos REPO/LZMA de GDDV, descompactados do arquivo AML sem avaliar o método, contêm `/participants/IETM.D0/psvt`, `/participants/TCPU.D0/ppcc`, tabelas `zyp_default/quiet/extreme` e ações PL1MIN, PL1MAX e PL2PowerLimit. São dados para um consumidor de política térmica. O próprio GDDV escreve FANT no EC e envia EC6E(0x83). Os eventos do cabo não chamam GDDV (`acpi/DSDT.dsl:1191`, `acpi/SSDT1.dsl:138`, `:2440`, `:2472`, `:2500`).
- **Alta para destino e condição.** Os 0x80/0x81 de _Q20 vão à bateria. O 0x80 dos ramos de _Q29 vai à zona térmica. SPPC pode notificar processadores com 0x80. BPNT envia IETM/0x86 sob DPTF, chamado em GUAM sob PSCP. WMBH 0x16 chama WSMI, ajusta ODV0 para 2 no modo 4 e envia IETM/0x88, com DPTF=1 e índice 0x0B. ODVP expõe ODV0. TEVT encaminha um código fornecido pelo chamador a IETM, TCPU ou TPCH. Não se vê uma chamada a TEVT, BPNT ou WMBH em _Q20/_Q29 (`acpi/SSDT1.dsl:478`, `:751`, `:2416`; `acpi/DSDT.dsl:29453`, `:29525`; `acpi/SSDT10.dsl:4555`, `:4579`).
- **Alta sob as condições medidas no Linux.** OSYS=0x7DF, DPTF=1, S0ID=0, PSCP=0, PLCS=0 e PLVL=0x1194. A notificação gráfica não entra em GUAM por esse caminho. PSCP e PLCS também fecham os ramos BPNT e SPL1/RPL1. PLVL sozinho não aplica um limite. Esses valores foram lidos no Linux (`acpi/SSDT5.dsl:2786`, `acpi/DSDT.dsl:29525`, `:29557`).
- **Autoria indeterminada.** O EC pode reconhecer a fonte e sinalizar uma restrição elétrica. BIOS/SMM ou um consumidor DTT no SO podem programar orçamentos. O hardware pode sinalizar PROCHOT ou EDP sem alterar nenhum MSR de configuração observado. WSMI dispara a SMI via SystemIO e oculta o que o handler faz. Nos handlers do cabo não há setter de Psys, PL4 ou ICCMax, nem evidência de um consumidor DTT ativo no Sequoia. A mudança de patamar, por si só, não identifica o escritor (`acpi/SSDT10.dsl:2071`, `acpi/DSDT.dsl:28538`, `:28566`).
- **Baixa para a segunda conexão.** Duas fases de identificação da fonte, estabilização no EC, debounce ou avaliação tardia de _PSR por um driver são compatíveis com a medida. O AML não impõe ordem _Q20 → _Q29, nem espera entre os dois. USB-PD é hipótese apenas se a fonte usada negociar por USB-C. O conector e o contrato não foram registrados. ACWT não demonstra negociação e PSRC/PBOK não aparecem como métodos. Compare ac, btst e actp_raw com o instante em que o motivo ativo de 0x64F muda. A coincidência ajudaria a localizar a transição, sem provar sua causa (`acpi/DSDT.dsl:28538`, `:28566`, `:51982`).

### Proposta para uma rodada futura, em ordem de teste

1. **Reavaliar ACAD._PSR uma vez na tomada**, comparando os diagnósticos antes e depois. Baixo risco. Lê ACDF e atualiza nomes AML e o byte PWRS na GNVS (RAM de firmware). Não há escrita direta em EC, MSR ou registrador MMIO de potência. Pode apenas alinhar o estado lido pelo firmware. _BST pode complementar a leitura de estado, atualizando o pacote AML e RCAP (`acpi/DSDT.dsl:52010`, `:52381`).
2. **Reemitir apenas Notify(ACAD, 0)** por meio de um pequeno método AML futuro. Isso permite ao driver refazer a consulta. Risco baixo a moderado de reenumeração ou de ações indiretas pelo consumidor. O Notify não escreve diretamente em EC/MSR/MMIO. O tratamento do aviso pode fazê-lo. Só tomar o próximo passo depois de correlacionar aviso e mudança de potência (`acpi/DSDT.dsl:28552`).
3. **Considerar _Q29 somente com ACDF confirmado e evidência de participação de TZ01/PEGP.** Risco moderado. Preserva a seleção _QC8/_QC9 do firmware. O AML só lê campos e notifica nessa rota, mas drivers térmicos ou gráficos podem mudar limites e energia da GPU. Não reproduz a identificação física da fonte. IETM/0x88 só teria interesse após identificar um consumidor. É aviso de perfil, fora da sequência do cabo (`acpi/DSDT.dsl:28566`, `:28692`, `acpi/SSDT10.dsl:4579`).

**Excluir do ensaio.** _Q20 limpa SMST no EC. GDDV escreve no EC. PPCC pode alcançar MMIO. GUAM/SPL1 escreve no PL1 MMIO. WMBH 0x16 dispara SMI com efeitos internos desconhecidos e o modo 4 já falhou em mudar o patamar. Nenhum deles é um substituto de leitura segura. Não há método de firmware demonstrado que reaplique Psys/PL4/ICCMax sob demanda. Forçar esses limites poderia ultrapassar a capacidade da fonte ou do regulador (`acpi/DSDT.dsl:28561`, `:29476`; `acpi/SSDT1.dsl:677`, `:2447`; `acpi/SSDT10.dsl:4555`).

## Rodada 4: IDPF/GDDV

No Linux, a leitura informada de EMBX mostrou CAUM=0 e IDPF=0x55. Os bytes ficam em 0xFE708AD1 e 0xFE708AD2 (`acpi/DSDT.dsl:28331`, `:28420`). O driver int3400 usa GDDV para obter o data vault. Neste dump, GDDV é o único método que atribui a constante 0x55 a IDPF. Antes, escolhe ODV0 e FANT conforme CAUM e envia EC6E(0x83). _PTS salva IDPF em IETM.RDPF e _WAK o restaura (`acpi/SSDT1.dsl:2440`, `:2471`, `acpi/DSDT.dsl:29159`, `:29436`). **Alta certeza** para essas operações AML. No ANV15-52, Thatisjigen descreve duas colunas de PL1 e usa IDPF=0x55 temporariamente ao pedir a mudança de modo (`src/acer-nitro-anv15-52-macos/efi/acpi/SSDT-NITRO.dsl:94`, `:181`). **Hipótese para o ANV15-51:** o macOS pode iniciar com IDPF=0 e o EC pode escolher o orçamento baixo de 19–24 W. Faltam a leitura inicial e a comparação sob carga, sem reconectar a fonte. A Etapa 6 separa o efeito de GDDV do pedido posterior de modo 4. Uma subida após GDDV isoladamente ainda inclui os efeitos sobre ventilação e ODV0.

## Rodada 5: HWP/XCPM

Resultado no Mac (EFI gddv): `idpf`=0x55 e `pl1_mmio`=55 W aplicados, `perf_limit_status`=0, e mesmo assim ~21–24 W
com carga até tirar e reconectar o cabo (depois 33–38 W, sem nenhum valor do firmware mudar).

Bits (SDM, status 0–15, log = status+16; logs ficam gravados até alguém limpar):
- `ring_perf_limit_reasons` 0x4000000: só bit 26 = log de PL1. 0x5000000: + bit 24 = log de "Other". Nenhum status ativo.
- `gfx_perf_limit_reasons` 0x1000100: bit 8 (Other) ativo na GPU integrada + seu log. Não limita os núcleos.
Certeza média: a numeração dos bits de 0x6B0/0x6B1 varia por geração.

Conclusão: nada no hardware está limitando. A próxima leitura (`cpu_msrs`) mostra se o macOS pede uma frequência
máxima ou EPP diferentes antes e depois do evento do cabo. A pesquisa sobre o XCPM ficou pendente.

## Rodada 6: o que o cabo muda

Diff medido (mesmo boot, com carga): presa `HWP_REQUEST` 4/46/13–41/EPP 128, 0,8–2,2 GHz; solta desired 46, EPP 0 em
alguns núcleos, 3,6 GHz (P) e 3,4 GHz (E). `HWP_CAPABILITIES` "mais eficiente" 12→13 (P) e 9→10 (E).

Decodificação (SDM, `PERF_LIMIT_REASONS`: bit 0 PROCHOT, 1 térmico, 4 regulação de residência, 5 média térmica,
6 alerta térmico do VR, 7 TDC do VR, 8 "Other"/EDP, 10 PL1, 11 PL2, 12 turbo máximo, 13 atenuação de turbo;
log = bit + 16; certeza média para Raptor Lake):
- Core antes 0 / 0. Depois `perf_limit_reasons` 0x1010000 = log de PROCHOT (16) + log de Other (24); `perf_limit_log` 0x101.
  Nenhum status ativo: o PROCHOT foi breve, no momento da troca.
- Ring antes 0x20000 = log térmico. Depois 0x1020000 = log térmico + log de Other.
- Gfx depois 0x1010100 = Other ativo na GPU integrada + logs de PROCHOT e Other.

Leitura: na troca de adaptador o EC aciona o PROCHOT# (sinal elétrico, não aparece no ACPI: `_Q20`/`_Q29`/`_QC8`/`_QC9`,
DSDT.dsl:28538–28740, só fazem Notify em ACAD, BAT1, PEGP e TZ01). O PROCHOT força os núcleos ao mínimo; a volta
gera um evento de HWP, e o XCPM sai do estado em que pede `desired` baixo. `mode=4` e `GDDV` mexem em PL1/tabela do
EC, não acionam PROCHOT, por isso não soltam. Hipótese, a confirmar com `hwp_status` na Etapa 9.

### Correção do usuário (2026-12-22)

O cabo sozinho **não** solta. Só solta se antes rodar `gddv=1`, `mode=1` e `mode=4`. São duas partes:
1. `GDDV` + troca de modo liberam o limite do firmware (`IDPF`=0x55, `pl1_mmio`=55).
2. O evento do cabo faz o XCPM recalcular o `desired` do HWP.
A automação final precisa das duas. A parte 2 ainda não tem substituto: falta a Etapa 9 e testar o `acpulse`
**depois** da parte 1.
`acpulse` testado depois da parte 1, mesmo boot, com carga: ~21,6 W antes, ~22,5 W depois, ~21,7 W repetindo. Não solta.
O aviso de fonte de energia ao macOS não substitui o evento do cabo.

## Rodada 7: topologia e EC

Etapa 9 (depois da parte 1, com carga): presa ~27 W, E-cores com `desired` 13 a 1,3 GHz, P-cores 13–46 a 2,8–3,6 GHz;
solta ~35 W, `desired` 46 em quase todos, P 3,6 GHz e E 3,4 GHz. HWP max 46 e EPP 128 nas duas. `hwp_int` = 0 em
todos os núcleos: o macOS não usa notificações do HWP. `hwp_status` igual. `pmset -g therm` 100/100 e
`machdep.xcpm` igual. O macOS não aplica limite: só pede `desired` baixo, sobretudo nos E-cores.

Hipótese: com o CpuTopologyRebuild padrão, os E-cores aparecem como threads extras dos P-cores, e o XCPM os
deixa com `desired` baixo até um evento forte (o cabo) recalcular tudo. Teste: Etapa 10 (A sem CTR, B `ctrsmt=off`).

EC: os bytes 0x12/0x13 (02 → 01) não têm nome no DSDT. Os vizinhos 0x14–0x17 são `PL1H/PL1L/PL2H/PL2L`
(DSDT.dsl:28021–28024), limites de potência do EC que nenhum código ACPI lê ou escreve. Ver se mudam no diff.

EC, linha 0x10 (diff completo do usuário): antes `58 29 02 02 01 B8 03 98`, depois `20 C8 01 01 01 B8 03 98`.
- 0x14–0x17 (`PL1H/PL1L/PL2H/PL2L`) não mudam: `01 B8` e `03 98`. Se for em décimos de watt, 44,0 W e 92,0 W (sem confirmação).
- 0x10–0x11 mudam como um valor de 16 bits (0x5829 → 0x20C8): leitura analógica ou contador, sem nome no DSDT.
- 0x12–0x13 mudam juntos de 02 para 01: estado, sem nome no DSDT. Candidato a estado do adaptador ou da carga.
Certeza baixa para os três.

### Diff completo do `ec_dump` (presa → solta, com carga), nomes do DSDT (`ERAM`, DSDT.dsl:28016)

| Bytes | Mudança | Campo | O que é |
|---|---|---|---|
| 0x22–0x29 | `14 11`→`13 11` etc. | `B1C1`–`B1C4` (16 bits) | tensão das células da bateria (~4,37 V), queda mínima |
| 0x82–0x83 | `56 44`→`50 44` | `MBVG` (16 bits) | tensão da bateria (~17,49 V) |
| 0x51, 0x52, 0x5E | +1 | `ETP1`, `ETP2`, `ETP5` | temperaturas |
| 0x58, 0x59 | 3E→44, 32→33 | `CTMP`, `GTMP` | temperatura da CPU e da GPU |
| 0x56 | 3E→44 | sem nome | igual ao `CTMP`: cópia da temperatura da CPU |
| 0x7A | 19→1A | `MTMP` | temperatura |
| 0x5C–0x5D, 0x6A–0x6B | sobem | `CPUF`, `GPUF` | ventoinhas |
| 0x4F, 0x55 | 0A→0B | sem nome | sobem junto com as temperaturas: provável nível térmico/da ventoinha |
| 0x9B | 2B→2A | sem nome | provável temperatura ou nível da bateria |
| **0x0A–0x13** | `80 58 C5 C5 C5 C5 58 29 02 02` → `20 C9 C9 C8 CA D2 20 C8 01 01` | **sem nome** | **único bloco que não é sensor** |

Não mudam: `ACDF` (0x40 bit 0 = 1), `BTST` (0x48), `ACTP` (0x6D), estado da bateria (0x71/0x72), `PL1H–PL2L` (0x14–0x17).
O bloco 0x0A–0x13 é o candidato a estado interno da troca de adaptador (0x12–0x13: 02 → 01). Nenhum código ACPI o
lê ou escreve, então é estado privado do firmware do EC. Certeza baixa sobre o significado.

Variante A (sem CpuTopologyRebuild e sem patch de HT): 12/12 núcleos, ~25 W com carga sem mexer no cabo, `desired`
ainda misto (13–46), E-cores a 2,6 GHz. Não resolveu: a topologia não é a causa. Pendrive voltou para
`EFI-pendrive-antes-topologia-2026-12-22`. Variante B descartada.

## Solução (Etapa 12 e 13)

São duas partes, e as duas são necessárias:
1. **Firmware:** `GDDV` grava `IDPF`=0x55 (tabela alta do EC); `mode=1`, 2 s, `mode=4` (`WMBH 0x16`) sobem o
   `pl1_mmio` de 25 para 55 W. O wake volta o `pl1_mmio` para 25 W mas mantém o `IDPF`, então no wake basta a troca de modo.
2. **macOS:** o XCPM pede `desired` baixo e EPP 128 e reescreve o `HWP_REQUEST` (0x774) a cada ~4 s. O kext
   reaplica `desired`=0 e EPP=0 (mín./máx. intactos) por timer de 1 s.
Resultado: 34,6–36,7 W sustentados com carga, sem mexer no cabo (Etapa 12). A Etapa 13 automatiza no boot e no wake,
só na tomada. Pendente: correção das unidades dos P-cores (`max` 58) para liberar 4,6 GHz num núcleo.

## Causa da falha antiga no boot na bateria (Etapas 15 e 17)

Na EFI autolog, um boot na bateria deixava o kext carregado e sem instância (`"SMCAcerNitro"=0` no ioreg, sem log).
A suspeita era a primeira leitura do EC fora da faixa, mas ela veio normal no boot seguinte. A causa real apareceu na
Etapa 17: a rotina de carga do SDK do Lilu chama `requestAccess()` com `IOLockTryLock` e desiste se outro plugin segura
a trava naquele instante (LockError). É uma corrida, sem relação com a bateria: por isso era intermitente. Corrigida
na gui2 com uma rotina de carga própria que espera pela trava (`kexts/SMCAcerNitro/kern_start.cpp`).
