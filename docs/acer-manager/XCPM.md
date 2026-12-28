# XCPM e fonte de energia (AC/bateria) - ANV15-51

Pesquisa somente leitura. Nada foi alterado fora deste arquivo.

## 1. Como o XCPM escolhe o perfil

- Fatos confirmados em fontes públicas (CPUFriendFriend, guias):
  - O CPUFriend injeta dados em `IOPlatformPowerProfile` do `<board-id>.plist` do X86PlatformPlugin.
  - O dado principal é o array `FrequencyVectors`. Cada vetor tem bytes de LFM, `epp` e `perf-bias`.
  - O CPUFriendFriend só troca o byte seguinte ao marcador `epp` / `perf-bias` e o byte de LFM, em todos os vetores.
  - O CPUFriendFriend não separa AC de bateria. Um conjunto de valores por vetor.
  - Em CPU com HWP, o EPP do vetor vira o campo EPP do `IA32_HWP_REQUEST`. 0x00 = desempenho, 0xFF = economia. 0xC0 ou mais = economia.
- Inferência (certeza média): o XCPM mantém mais de um vetor no array. Ele escolhe o índice conforme o estado de energia do sistema (fonte, modo de baixa energia, perfil do powerd). Não achei documentação pública da regra de seleção. A Apple não publica. Só dá para confirmar lendo o plist e o `ioreg`.
- Não achei fonte pública com as chaves literais "PowerSource"/"AC"/"Battery" no plist. Não afirmo que existam.
- Não achei relato público igual ao seu ("preso baixo até reconectar o carregador"). Fica como hipótese sem confirmação externa.

URLs:
- https://github.com/corpnewt/CPUFriendFriend/blob/master/CPUFriendFriend.py
- https://github.com/corpnewt/CPUFriendFriend
- https://github.com/acidanthera/CPUFriend
- https://www.hackintosh-forum.de/forum/thread/48025-cpufriend-guide-hwp-speedstep-x86platformplugin-vs-acpi-smc-platformplugin/
- https://elitemacx86.com/threads/how-to-enable-cpu-power-management-on-macos-intel-amd.93/
- https://rampagedev.com/optimizing-legacy-hackintosh-power-management/
- https://www.tonymacx86.com/threads/skylake-hwp-enable.214915/page-21
- https://www.insanelymac.com/forum/topic/344603-high-power-consumption-despite-using-cpufriend/
- https://github.com/the-darkvoid/XPS9360-macOS/issues/26
- Dortania (guia de PM, não consultado a fundo): https://dortania.github.io/OpenCore-Post-Install/universal/pm.html

## 2. VirtualSMC / SMCBatteryManager (código local)

Base: `~/Documentos/hackintosh-mac/acer-manager/src/VirtualSMC/Sensors/SMCBatteryManager/`

- Leitura de `_PSR`: `ACPIACAdapter.cpp:15`, `device->evaluateInteger("_PSR")` (const em `ACPIACAdapter.hpp:48`). Se a chamada falhar, `connected` fica `false` (linhas 14-17).
- Quem chama: `BatteryManager::checkDevices()` em `BatteryManager.cpp:63-65`. Não há leitura de `_PSR` fora dele.
- Dois gatilhos, ambos chamam `checkDevices()`:
  - Notificação ACPI: `findACAdapters()` registra `registerInterest(gIOGeneralInterest, acpiNotification)` no device ACPI0003 (`BatteryManager.cpp:165`). `acpiNotification` (linhas 193-220) trata `kIOACPIMessageDeviceNotification`. Ou seja, qualquer Notify no ACAD (0x80 etc.) dispara. Ele também liga o quick poll (linha 207-208) e chama o handler do SMBus (linha 214-215).
  - Polling por timer: normal a cada 60 s (`ACPIBattery.hpp:40`), rápido a cada 1 s após notificação (`ACPIBattery.hpp:35`). Reagendado no fim de `checkDevices` (linhas 89-100).
  - Também em `wake()` (linha 222-231).
- Publicação ao macOS: `externalPowerNotify()` (`BatteryManager.cpp:104-107`) chama `IOPMrootDomain::receivePowerNotification(kIOPMSetACAdaptorConnected | kIOPMSetValue*status)`. Essa é a única via para o IOPMrootDomain. O `ExternalConnected` do AppleSmartBattery é derivado pelo macOS, não escrito por este kext.
- Só notifica quando o valor muda ou na primeira checagem: `BatteryManager.cpp:83-86` (`!initialCheckDevices || mudou`).
- Primeiro estado no boot: `BatteryManager::start()` (linhas 307-314) roda `checkDevices()` uma vez, chamado em `SMCBatteryManager.cpp:77` quando o AppleSMC fica disponível. Se `_PSR`=1, manda "AC conectado" uma única vez. Se o EC ainda não responde, `_PSR` falha, vira "desconectado", e a correção vem no poll de até 60 s.
- Chaves SMC: `ACIN`, `ACEN`, `ACFP` leem `externalPowerConnected()` ao ser lidas (`KeyImplementations.cpp:32-37`, registro em `SMCBatteryManager.cpp:86-89`). `AC-N` real fica registrada só no bloco de Big Sur em diante (linha 150), mas está dentro de `#if 0` (linhas 133-153), então `AC-N`/`AC-W`/`CHLC` de AC não são publicadas por ali. `CHLC` existe fixa em 1 (linha 120). `AC-N` tem um FIXME comentado (linhas 81-82).
- Boot-args: só `-vsmcdbg`, `-sbatdbg`, `-liludbgall` (debug, `SMCBatteryManager.cpp:190`), `-vsmcoff`, `-vsmcbeta` (`kern_start.cpp:13-22`) e `-vsmccomp` (`kern_vsmc.cpp:367`). Não existe `-vsmcbatdbg`. Não há quirk de AC.
- O kext usa logs `DBGLOG` ("bmgr", "acpic"); precisam de build DEBUG do VirtualSMC e `-vsmcdbg`.

## 3. Por que o primeiro "AC conectado" pode não aplicar o perfil

Honestidade: nenhuma destas causas está provada. Ordem por plausibilidade.

1. (certeza média) Corrida no boot. A notificação inicial sai de `start()` quando o AppleSMC aparece, cedo. O IOPMrootDomain/powerd/XCPM podem ainda não estar escutando ou o estado interno já era "AC=true" por padrão, então não há "mudança" e o XCPM não reavalia. O perfil inicial fica o de default (conservador). A reconexão gera transição real 1->0->1 e força reavaliação.
2. (certeza baixa-média) O XCPM escolhe o vetor/EPP na transição de estado do powerd e não relê no boot. O powerd só reaplica em evento de fonte.
3. (certeza baixa) `_PSR` retornou 0 no 1o read (EC pronto tarde). O poll de 60 s corrigiria sozinho. Como o sintoma persiste, isto é improvável, a menos que o EC reporte errado até a 1a transição.
4. Contra a hipótese "VirtualSMC erra": o código relê `_PSR` a cada 60 s e notifica em mudança. Se o `_PSR` estivesse certo, o rootDomain recebe o valor certo. Logo o problema parece estar depois do VirtualSMC (rootDomain -> powerd -> XCPM), ou no valor de `_PSR`.

## 4. Propostas ranqueadas (sem mexer no cabo)

Ranking por segurança x chance de funcionar.

1. (c) CPUFriend permanente (menor risco, mais provável de resolver se for EPP/vetor):
   - Gerar `CPUFriendDataProvider` com CPUFriendFriend para `Mac-E1008331FDC96864`.
   - Ajustar EPP (ex.: 0x20 a 0x40), perf-bias baixo, LFM coerente. Aplicar em todos os vetores, o que cobre o vetor "bateria".
   - Escreve: só um kext e `config.plist` (Kernel > Add). Reversível por remover o kext.
   - Limite: se o problema for HWP max/limite por outro mecanismo, não resolve. Validar com `sysctl machdep.xcpm.vectors_loaded_count` = 1.
2. (a) Reavaliação por evento ACPI sem cabo (risco baixo-médio):
   - Em kext próprio ou como patch no VirtualSMC, chamar `BatteryManager::checkDevices()` com `externalPowerNotify(false)` seguido de `externalPowerNotify(true)` poucos segundos depois do boot (timer de ~20-30 s).
   - Mais fiel ao evento real: no IOACPIPlatformDevice do ACAD, chamar `device->messageClients(kIOACPIMessageDeviceNotification, ...)` simulando o Notify 0x80. Isso dispara os mesmos clientes (SMCBatteryManager e AppleACPIACAdapter).
   - Escreve: só estado do kernel (rootDomain, nada em NVRAM/hardware). Risco: piscar para bateria por 1 s (pode acionar limites do powerd). Se o `_PSR` real for 1, a segunda notificação restaura.
   - Alternativa sem kext: SSDT `Notify(\_SB.PC00.LPCB.EC0.ACAD, 0x80)` num `_INI`/timer. Mas o ACPI não tem timer pós-boot. Possível por `Method(_WAK)` ou por escrita em OperationRegion. Mais invasivo.
3. (b) Republicar só AC (`receivePowerNotification`) duas vezes (false, true), sem Notify no ACAD. Subconjunto do (a). Risco baixo. Pode não reavaliar o XCPM se ele escutar o evento ACPI/AppleSmartBattery e não o rootDomain.
4. (d) Escrever `IA32_HWP_REQUEST` (MSR 0x774) via kext ou `wrmsr` por core: só proposta. Risco alto: o XCPM reescreve em ciclos, então o efeito pode durar pouco. Pode também gerar comportamento instável por core híbrido (P e E têm limites distintos). Não recomendo antes de medir.

## 5. Leituras que confirmam ou refutam a hipótese (no Mac, antes e depois da reconexão)

Fazer duas coletas: preso (boot) e solto (após reconectar). Comparar.

- `ioreg -rn AppleSmartBattery | egrep "ExternalConnected|IsCharging|AdapterInfo|FullyCharged|ExternalChargeCapable"`
- `pmset -g ps` e `pmset -g batt`
- `pmset -g | egrep "powermode|lowpowermode|Sleep On Power Button"` e `pmset -g custom`
- `ioreg -rn IOPMrootDomain -l | egrep -i "ACAdaptor|ExternalConnected|PowerSource|LowPower"`
- `pmset -g log | egrep -i "AC|Power Source|Adapter" | tail -40`
- X86PlatformPlugin: `ioreg -l -w0 | egrep -i "X86PlatformPlugin|IOPlatformPowerProfile|FrequencyVectors|PowerProfile|epp|hwp"`
- `sysctl machdep.xcpm` (vectors_loaded_count, mode, e outras chaves que existirem)
- `sudo pmset -g thermlog` e `sudo powermetrics --samplers cpu_power,smc -n 1` para conferir qual limite aparece.
- Diferença decisiva: se `ExternalConnected` já é Yes preso e o comportamento muda mesmo assim, a causa não é a fonte (refuta a hipótese; investigar EPP/HWP/PL por outro caminho, por exemplo `rdmsr 0x774` por core antes/depois e `0x770`/`0x771`).
- Se `ExternalConnected` é No preso e vira Yes depois, a hipótese se confirma e o foco é `_PSR`/rootDomain (propostas a/b).
- Opcional: build debug do VirtualSMC com `-vsmcdbg` e `log show --predicate 'senderImagePath CONTAINS "SMCBatteryManager"'` para ver o 1o `_PSR`.

## Atualização (Rodada 6)

Preso, o XCPM pede `desired` 13–41 com EPP 128 mesmo com carga total. Depois do cabo, `desired` 46 e EPP 0. O cabo
gera um PROCHOT breve (log em `PERF_LIMIT_REASONS`). Ver `PL1-MACOS.md`, Rodada 6. O `acpulse` (aviso falso de
cabo ao macOS) não soltou, o que tira a culpa do aviso de fonte de energia e aponta para o evento de hardware.

## Rodada 7

`hwp_int` = 0 em todos os núcleos: o XCPM não usa interrupções/notificações do HWP. A mudança do cabo aparece só
como `desired` subindo (13 → 46), sobretudo nos E-cores. CPUFriend (EPP nos vetores) não mexe no `desired`, então
provavelmente não basta enquanto o XCPM mandar `desired` baixo. Reescrever o 0x774 (opção C) resolveria o
sintoma, mas o XCPM reescreve o registro a cada troca de ratio (`ratio_changes_total` sobe), então o kext teria
de repetir sempre. Teste antes: topologia (Etapa 10 do TESTE-MAC.md).

## HybridPM (Thatisjigen) e o SMBIOS

O HybridPM (github.com/Thatisjigen/HybridPM, derivado do XE-PM do JulioNectar; licença "Thou Shalt Not Profit")
faz a opção C de forma permanente: 20 s e 60 s depois do boot põe os núcleos para escolher o clock e EPP 64, e
converte as unidades do HWP dos P-cores híbridos (o XCPM escreve em 100 MHz; num P-core híbrido a unidade vale
~78,7 MHz). Por isso `max` 46 vira ~3,6 GHz nos P-cores aqui. O gancho dele no XCPM foi conferido só em kernels do
Tahoe (25G…); em outro kernel o gancho fica desligado, então no Sequoia (24.x) precisa ser verificado.

SMBIOS: o Thatisjigen usa MacBookPro16,2 por causa do `displaypolicyd` (com 16,1 ele espera um MUX e a USB-C não
acende), não por desempenho. O XCPM carrega os vetores de frequência do X86PlatformPlugin pelo board-id; 16,1 é o
perfil de um Coffee Lake-H de 45 W, 16,2 o de um Ice Lake de 28 W. Nenhuma fonte encontrada mostra que trocar o
SMBIOS mude o `desired` preso; não recomendo trocar só por isso (afeta iServices, display e a EFI).

## Etapa 11 e 12: opção C

Etapa 11 (um disparo): 26–28 W → ~35–39 W por ~70 s, depois volta a ~21–26 W; EPP volta a 128 e `desired` a 13 em
parte dos P-cores e em todos os E-cores. O XCPM reescreve o 0x774 em ~1 min. Etapa 12: timer que reaplica.

Unidades dos P-cores (avaliação, não implementado): `HWP_CAPABILITIES` dá highest 59 nos P-cores e 34 nos E-cores.
59 × 78,7 MHz ≈ 4,64 GHz (turbo de um núcleo do i5-13420H, 4,6 GHz) e 34 × 100 MHz = 3,4 GHz (E-cores): os P-cores
usam ~78,7 MHz por unidade e os E-cores 100 MHz. O XCPM escreve `max` 46 pensando em 4,6 GHz, o que vira ~3,6 GHz
nos P-cores. Correção: nos núcleos com CPUID.1A tipo 0x40, `max` = min(highest, arredondar(max × 100 / 78,7)) → 58.
Riscos: mais potência e calor em picos de um núcleo; o XCPM reescreve o `max` também, então iria no mesmo timer.

## Solução adotada

Timer no kext reaplicando `desired`=0/EPP=0 no 0x774 (o XCPM reescreve a cada ~4 s; 46 reescritas em 3 min),
mais `GDDV`/`mode` para o PL1. Automático no boot (+20 s) e no wake (+3 s), na tomada. Mesmo princípio do HybridPM.

## Escala dos P-cores (Etapa 16, aprovada)

O mesmo timer do `hwpboost` sobe o `max` do 0x774 dos P-cores (CPUID.1A tipo 0x40) para 58, limitado ao highest
do 0x771 (59); os E-cores ficam em 34. Resultado: P-cores a 4,5 GHz com 1 ou com 12 núcleos ocupados (antes 3,6 GHz),
43–45 W por ~15 s com os 12 threads, pacote ~76 °C. `kern.acernitro.pscale` (1/0) e `-acernitropscaleoff`.

## HWP ainda desligado no começo do boot (Etapa 18)

Até alguns segundos depois do start do kext, o XCPM ainda não ligou o HWP (`IA32_PM_ENABLE` bit 0 = 0) e o 0x774 não
vale. O boost não acha núcleo e, sem nova tentativa, ficava em 0. Desde a gui3 a sequência tenta de novo a cada 2 s por
até 60 s; na prática o boot normal (20 s) já pega o HWP ligado. Com o boost em 0, o PL1 continua em 55 W: quem limita é
o pedido do XCPM (desired baixo, EPP 128), ~25 W com carga.
