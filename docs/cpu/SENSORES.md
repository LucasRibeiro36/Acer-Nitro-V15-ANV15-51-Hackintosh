# Sensores de CPU e ventoinha (2026-12-21)

Nada foi alterado. Só leitura: `smcread -s`, IORegistry, log do boot, log do OpenCore e o código-fonte.

## Hashes conferidos
- `VirtualSMC-1.3.8-RELEASE.zip`: 2e29a8aaf91b4eb0bcdf5913ed17e70f5cf76531122acd4132eff7813a54de8b (igual ao digest publicado no GitHub)
- `Tools/smcread`: 5eaff5bfb6eb0ab861bced81104f11dda5b50c6b19d28a3d582d185accde7b16
- Pacote extraído em `~/hackintosh/cpu/vsmc-1.3.8/x/`. Fontes: `~/hackintosh/cpu/src-vsmc` (VirtualSMC 1.3.8) e
  `~/hackintosh/cpu/src-lilu` (Lilu 1.7.2).

## 1. Chaves do SMC [medido, `smcread -s` > `smcread-s.txt`]
- São 88 chaves públicas e **nenhuma de temperatura**: não há `TC0P`, `TCXC`, `TC0D`, `TC0C`, `TC0E` nem nenhuma `T*`.
- Ventoinha: `FNum = 00` (zero ventoinhas) e `FAC0 = 00`. Não há `F0Ac`.
- O que existe: chaves básicas do VirtualSMC e as da bateria (`B0*`, `BC1V`, `AC*`, do SMCBatteryManager).
- É por isso que o Stats não mostra nada e o `powermetrics --samplers smc` dá "Invalid key detected".

## 2. SMCProcessor 1.3.8 no i5-13420H: não publica [medido + lido no código]
- O kext carrega, mas **não sobe**. O IOKitDiagnostics mostra `"SMCProcessor"=0` instâncias, enquanto VirtualSMC e
  SMCBatteryManager têm 1 cada. O provedor que ele procura existe (`AppleACPICPU` com `processor-index = 0`).
- **CPU real** [log do OpenCore]: `Signature B06A2 Stepping 2 Model BA Family 6` = **Raptor Lake-H/P, modelo 0xBA**.
  O macOS vê modelo 165 (0xA5, Comet Lake) por causa do `Kernel/Emulate/Cpuid1Data`, mas o Lilu lê o CPUID direto do
  processador e enxerga 0xBA.
- **Lilu 1.7.2** (`kern_cpu.cpp`): só conhece Raptor Lake 0xB7 (S) e 0xBF (HX). O 0xBA cai no `default`, e a geração
  vira `CpuGeneration::Unknown`.
- **SMCProcessor** (`SMCProcessor.cpp`, em `start`): `if (cpuGeneration == Unknown ...) { SYSLOG("failed to find a
  compatible processor"); return false; }`. Então ele desiste e não cria nenhuma chave.
- Resposta: o SMCProcessor "suporta" Raptor Lake, mas **depende do Lilu reconhecer o modelo**, e o Lilu 1.7.2 não
  reconhece o 0xBA. Neste processador, **não publica**.
- A correção existe no Lilu `master`: commit `0d57dee` (2026-11-16), "Add Raptor Lake-H CPU model", que liga
  `CPU_MODEL_RAPTORLAKE_H = 0xBA` a `RaptorLake`. Ela vai sair no **Lilu 1.7.3**, que **ainda não foi lançado**
  (a versão mais nova publicada é a 1.7.2).
- A linha "failed to find…" não aparece no log unificado deste boot. O resto do diagnóstico não depende dela.

## 3. Alternativas para ler a temperatura, da mais segura para a menos
1. **Boot-arg `lilucpu=17` na EFI** (17 = `CpuGeneration::RaptorLake` no enum do Lilu 1.7.2). Faz o Lilu e os plugins
   assumirem Raptor Lake, e o SMCProcessor passa a subir e publicar `TC0C`/`TC0c` por núcleo e `TC0D`/`TC0E`/`TC0F`
   do pacote (leitura dos MSRs térmicos e de energia).
   - Por que é a mais segura: não entra nenhum binário novo, e desfazer é só tirar o boot-arg (ou usar a EFI antiga
     do pendrive).
   - Risco: vale para **todos** os plugins do Lilu (AppleALC, WhateverXe, CpuTopologyRebuild, NVMeFix, RestrictEvents
     etc.). Hoje eles enxergam "Unknown". Algum que mude de comportamento com Raptor Lake pode quebrar o boot ou o
     vídeo, e o WhateverXe é o principal ponto de atenção [não verificado]. Testar com a EFI de reserva à mão.
   - Não confirmado no 15.8.4 com este conjunto de kexts: só um boot de teste responde.
2. **Lilu compilado do `master`** (com o 0xBA). Resolve na raiz, sem forçar geração. Mas troca o kext base de todos
   os plugins por uma versão não lançada. Risco maior que o da opção 1.
3. **Esperar o Lilu 1.7.3 oficial** e trocar só o Lilu. É o caminho limpo a médio prazo.
4. Sem mexer na EFI **não há jeito seguro**: o macOS não deixa ler os MSRs térmicos sem um kext. O Intel Power Gadget
   foi descontinuado e exige instalar o kext dele. Não recomendo.

## 4. Ventoinha [medido + inferido]
- O SMC não tem ventoinha (`FNum = 0`). Não existe `PNP0C0B` (ventoinha ACPI) no IORegistry, só o EC (`PNP0C09`,
  `AppleACPIEC`). As SSDTs da EFI são EC-USBX, PLUG-ALT, PMC e PNLF, e nenhuma trata de ventoinha.
- O VirtualSMC só lê ventoinhas por SMCSuperIO (chips Super I/O de desktop) e SMCDellSensors (só Dell). **O EC da Acer
  não tem plugin.** O ECEnabler só permite ler campos de 16 bits do EC (usado pela bateria) e não publica ventoinha.
- Conclusão: **hoje não dá para ler a ventoinha no macOS neste notebook.** Daria apenas com trabalho sob medida:
  achar no DSDT o campo de rotação do EC da Acer e escrever uma SSDT ou um plugin que o publique no SMC (`FNum`,
  `F0Ac`). Não há nada pronto e confiável. Não verificado se o DSDT expõe esse campo.
