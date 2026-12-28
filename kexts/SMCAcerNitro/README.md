# SMCAcerNitro

Plugin de telemetria do VirtualSMC para o **Acer Nitro ANV15-51**, com macOS Sequoia 15.8.4 em x86_64. O serviço associa-se ao EC ACPI de identificador PNP0C09. Ele mapeia os 256 bytes a partir do endereço físico 0xFE708500 para leitura sem cache. As leituras são de um byte por acesso. Os sensores só leem a janela. Os controles abaixo chamam métodos WMI do firmware (WMID). O kext não grava diretamente na janela do EC. Os efeitos internos das chamadas ao firmware dependem do método.

| Key | Tipo | Origem e interpretação |
| --- | --- | --- |
| F0Ac | flt | RPM da CPU, lidos em big-endian no EC em +0x5C e +0x5D |
| F0Mn | flt | Mínimo fixo da CPU, 0 RPM |
| F0Mx | flt | Máximo fixo da CPU, 7500 RPM |
| F1Ac | flt | RPM da GPU, lidos em big-endian no EC em +0x6A e +0x6B |
| F1Mn | flt | Mínimo fixo da GPU, 0 RPM |
| F1Mx | flt | Máximo fixo da GPU, 7500 RPM |
| FNum | ui8 | Duas ventoinhas |
| TC0P | sp78 | Temperatura CTMP da CPU em +0x58, em °C |
| TG0P | sp78 | Temperatura GTMP da GPU em +0x59, em °C. Zero é válido com a RTX parada. |

Todas as chaves são somente leitura. O máximo observado no Linux foi de aproximadamente 6534 RPM. Os limites publicados são informativos.

O dump do SMBIOS usado nesta EFI, `src/VirtualSMC/Docs/SMCDumps/MacBookPro16,1.txt:402,407–408,414,419–420`, registra as seis chaves de RPM como `flt ` de quatro bytes. Por exemplo, o mínimo original `0080E544` representa 1836 RPM em IEEE 754 little-endian. O SDK preserva os bits do float em `VirtualSMCSDK/kern_vsmcapi.hpp:213–215,322–324`. Na mesma árvore, `Docs/SMCSensorKeys.txt:8–9` lista o identificador hexadecimal de fpe2, e `Sensors/SMCSuperIO/ITEDevice.cpp:310,320,323` e `Sensors/SMCDellSensors/SMCDellSensors.cpp:50–52` escolhem fpe2 diretamente. Nesses registros de ventoinha, o tipo é definido pelo plugin.

Valores válidos: rotações de 0 a 10000 RPM e temperaturas de 0 a 110 °C. Uma primeira amostra fora da faixa vai para o log e é ignorada; o serviço sobe assim mesmo. Depois disso, o timer lê os sensores a cada segundo. Cada campo inválido conserva seu último valor válido. O timer para na suspensão e volta a funcionar ao acordar. As consultas SMC leem os valores em cache.

TG0P consta como temperatura de proximidade da GPU em VirtualSMC/Docs/SMCSensorKeys.txt. Aqui ela representa a leitura GTMP do EC. A versão local de SMCProcessor não registra essa key. O SMCProcessor fornece as demais leituras de CPU.

## Compilar no macOS

Com Xcode e o SDK do macOS disponíveis, coloque na mesma pasta de SMCAcerNitro.xcodeproj estes três itens, ou links para eles:

- MacKernelSDK/ com Headers/ e Library/x86_64/libkmod.a.
- Lilu.kext da distribuição DEBUG, incluindo Contents/Resources/Headers e Contents/Resources/Library/plugin_start.cpp.
- VirtualSMC.kext da distribuição DEBUG, com Contents/Resources/VirtualSMCSDK. Use versões correspondentes às dependências que a EFI carrega.

Abra o projeto no Xcode e compile o target SMCAcerNitro em Debug, ou execute nesta pasta:

```sh
xcodebuild -project SMCAcerNitro.xcodeproj -target SMCAcerNitro -configuration Debug CONFIGURATION_BUILD_DIR="$PWD/build"
```

O comando gera build/SMCAcerNitro.kext. O projeto compila o ponto de entrada padrão do Lilu, seleciona x86_64 e usa os headers de kernel do MacKernelSDK.

## Carregar com OpenCore

Guarde uma cópia inicializável da EFI. Copie SMCAcerNitro.kext para EFI/OC/Kexts e acrescente a entrada em Kernel > Add do config.plist **depois de Lilu.kext e VirtualSMC.kext**. Use Enabled = true, Arch = x86_64, BundlePath = SMCAcerNitro.kext, ExecutablePath = Contents/MacOS/SMCAcerNitro e PlistPath = Contents/Info.plist. MinKernel = 24.0.0 e MaxKernel = 24.99.99 limitam a entrada ao Sequoia. Reinicie para aplicar.

O kext tem a própria rotina de carga do Lilu (`kern_start.cpp`, `LILU_CUSTOM_KMOD_INIT`). A do SDK chama `requestAccess()` com `IOLockTryLock`: se outro plugin segura a trava do Lilu nesse instante, falha com LockError e o kext não sobe no boot inteiro. Era a falha intermitente do boot na bateria (kext carregado, nenhuma instância). A rotina própria espera pela trava; se o Lilu já tiver fechado os pedidos (TooLate), aplica as mesmas regras (boot-args e Sequoia) e sobe assim mesmo, porque o kext não usa nada do Lilu depois da carga. A primeira linha do log mostra o resultado: `lilu kmod start <ms>, requestAccess <n>, shouldLoad <n>, startSuccess <0|1>` (0 = ok, 1 = LockError, 6 = TooLate, 7 = Offline, −1 = não chegou).

Para desativar, acrescente `-acernitrooff` aos boot-args do OpenCore e reinicie. O plugin também respeita `-liludisable` e `-vsmcoff`. Para diagnóstico no build Debug, use `-acernitrodbg` e procure por `acernitro` no log do kernel.

## Limites de uso

PNP0C09 identifica a classe do EC em muitos computadores. O endereço físico é específico do mapa confirmado no Linux para este equipamento. Habilite a entrada apenas na EFI desse Nitro. Uma mudança de firmware ou um mapa diferente pode produzir leituras plausíveis porém incorretas, travamento ou panic, mesmo em leitura. Evite outro plugin que forneça alguma das chaves da tabela na mesma configuração. Se houver falha de boot, use a EFI de reserva para desabilitar a entrada.

O código novo usa BSD-3-Clause. LICENSE.txt inclui o aviso do VirtualSMC. Lilu, VirtualSMC e MacKernelSDK são dependências externas, com suas próprias licenças.

## Controles (`kern.acernitro.*`)

Só root escreve. Fora da automação descrita em "Modo de desempenho automático", o kext não age sozinho. Valor inválido devolve `EINVAL`. Cada escrita vai para o log com o prefixo `acernitro` (método, entrada, retorno do firmware). As chamadas usam `\_SB.PC00.WMID`, com o mesmo buffer de 8 bytes (u64 little-endian) do Linuwu Sense. Uma trava serializa todas as chamadas ACPI.

| Sysctl | Valores | Chamada ao firmware | Leitura |
| --- | --- | --- | --- |
| `perf` | 1, 2 | WMBH 0x16, entrada `0x040B`. Com 2, antes pede balanced (`0x010B`) e espera 500 ms | último byte de resposta (-1 = nunca chamado) |
| `mode` | 0 quieto, 1 balanced, 4 performance | WMBH 0x16, entrada `(modo<<8)\|0x0B` | último valor escrito (-1) |
| `fan` | 0 auto, 1 máx., 2 manual | WMBH 0x0E (14): `0x410009` auto, `0x820009` máx. Manual: ver abaixo | estado atual |
| `fan_cpu`, `fan_gpu` | 0 a 100 (%) | WMBH 0x10 (16): `((%*25600/100)&0xFF00)+índice`, índice 1 CPU e 4 GPU | valor guardado |
| `battlimit` | 0, 1 | WMBE 21: `{bateria 1, máscara 1, estado}` | WMBE 20, byte 3 da resposta |
| `usbcharge` | 0, 10, 20, 30 | WMAA 1: 663300, 659204, 1314564, 1969924 | WMAA 2, entrada 0x4; se não reconhecer, último valor |
| `kbtimeout` | 0, 1 | WMAA 1: `0x88402` desliga, `0x1E0000088402` liga | WMAA 2, entrada 0x88401; se não reconhecer, último valor |
| `fan0_rpm`, `fan1_rpm`, `cpu_temp`, `gpu_temp`, `ac` | somente leitura | nenhuma (valores em cache do EC) | RPM, °C, `ac` = bit 0 do byte +0x40 |

Notas:
- `fan=2` aplica `fan_cpu` e `fan_gpu`. O código copia `acer_set_fan_speed` do Linuwu. Um ventilador em 0 fica em automático. Os dois em 0 é automático. Os dois em 100 é o modo máximo.
- `battlimit` limita a carga a 80%.
- Sensores `fan0_rpm` (CPU), `fan1_rpm` (GPU), `cpu_temp` e `gpu_temp` usam os mesmos valores das keys SMC.
- Leituras de `battlimit`, `usbcharge` e `kbtimeout` consultam o firmware. Se falhar, devolvem -1 (ou o último valor).

### Regras de segurança das ventoinhas

- Piso: percentual manual de 1 a 29 vira 30.
- Watchdog: em modo máximo ou manual, sem escrita em `fan`, `fan_cpu` ou `fan_gpu` por `fan_timeout` segundos (padrão 120, de 10 a 300), volta para automático. O AcerNitroMenu baixa para 15 s enquanto está aberto e manda um keep-alive a cada 5 s; se o app travar, as ventoinhas voltam ao automático.
- Ao dormir, ao parar o kext e ao desligar ou reiniciar, volta para automático.
- Todo retorno vai para o `kern.acernitro.log`: `fan max|manual -> auto: watchdog|sleep|stop|shutdown (fan_timeout N s)`.
- `pkg_mw` (leitura): potência do pacote em mW, medida pelo MSR 0x611 numa janela de 50 ms (cada leitura demora isso). É um valor instantâneo: pode passar do PL1 dentro do tau de 56 s, até o PL2 de 115 W.
- Depois do sono, o estado é `fan=0`. Escreva de novo, se quiser.
- `-acernitroperfoff` nos boot-args não registra nenhum sysctl (controles, sensores e limites PL1/PL2). As keys SMC continuam iguais.

Motivo da chamada de `perf`: `../PL1-MACOS.md`.

Os máximos F0Mx e F1Mx são metadados. O pico medido foi 7284 RPM.
Os sysctls `pl1_msr`, `pl2_msr`, `pl1_mmio` e `pl2_mmio` em `kern.acernitro` são de leitura.
Mostram o limite habilitado em watts inteiros, arredondado para baixo.
O valor -1 indica limite desabilitado ou leitura indisponível. Cada consulta lê o hardware.

## Limites além do PL1 no ANV15-51

Os novos nós de `kern.acernitro` são de leitura. Cada consulta usa o MSR ou a janela ERAM já mapeada. Um MSR ausente, falha de leitura ou dispositivo suspenso retorna −1. Esse valor deve ser descartado antes de interpretar bits.

| Sysctl | Fonte | Unidade e interpretação |
|---|---|---|
| `perf_limit_reasons`, `perf_limit_status`, `perf_limit_log` | MSR 0x64F | Bruto de 64 bits, máscara atual [15:0], máscara histórica [31:16] deslocada |
| `gfx_perf_limit_reasons`, `ring_perf_limit_reasons` | MSR 0x6B0, 0x6B1 | Brutos de 64 bits por domínio, se disponíveis |
| `psys_pl1`, `psys_pl2` | MSR 0x65C [14:0], [46:32] | Watts programados para a plataforma inteira, inclusive quando desabilitados |
| `psys_pl1_enable`, `psys_pl2_enable` | MSR 0x65C [15], [47] | 0 desabilitado, 1 habilitado |
| `pl4` | MSR 0x601 VR_CURRENT_CONFIG [12:0] | Watts de pico do pacote neste cliente Raptor Lake. Zero indica campo zerado. Não informa ICCMax em ampères. |
| `pl1_msr_enable`, `pl2_msr_enable`, `pkg_msr_lock` | MSR 0x610 [15], [47], [63] | Bits de habilitação e bloqueio de alteração do limite de pacote |
| `actp_raw` | ERAM +0x6D, ACTP | Código bruto de 8 bits. Escala e classes de fonte desconhecidas. |
| `btst` | ERAM +0x48 bit 5, BTST | Bit devolvido pela consulta WMI de alimentação. Compare com o sensor existente `ac` (ACDF em +0x40 bit 0, cache de 1 s). |
| `battery_state` | ERAM +0x71 bits 0, 3, 6 e +0x72 bit 5 | Prioridade de BAT1._BST. 0 parada, cheia ou ausente. 1 descarregando. 2 carregando. |

Psys e PL4 usam a unidade de potência do MSR 0x606 [3:0], em múltiplos de 2 elevado a −PU watts. A saída trunca frações de watt. Para PL4, o driver Linux local confirma a máscara 0x1FFF e POWER_UNIT na entrada POWER_LIMIT4 de `intel_rapl_msr.ko`, tabela `rpi_msr+0x40`. Ver a ordem, a unidade e o layout em `/usr/src/linux-cachyos/include/linux/intel_rapl.h:46`, `:151` e `:161`. O Linux deste Nitro expõe o pico em µW. O nome histórico do MSR não basta para transportar a interpretação de outra geração. O limite programado e o consumo instantâneo são grandezas diferentes.

**MSR 0x64F no i5-13420H.** Cada linha mostra o bit em `perf_limit_status`, o bit no MSR bruto e a máscara hexadecimal do estado. Em `perf_limit_log` use a mesma máscara do estado. O log registra uma ocorrência desde o reset ou a última limpeza por outro agente. O kext nunca o limpa.

| Bit de estado | Bit de log no MSR | Máscara | Motivo de limitação do núcleo | Certeza¹ |
|---:|---:|---:|---|---|
| 0 | 16 | 0x0001 | PROCHOT. Pode ser sinal externo. | Alta |
| 1 | 17 | 0x0002 | Thermal. Proteção térmica interna. | Alta |
| 4 | 20 | 0x0010 | Residency State Regulation. Regulação de residência. | Média |
| 5 | 21 | 0x0020 | Running Average Thermal Limit. Limite térmico médio. | Média |
| 6 | 22 | 0x0040 | VR Therm Alert. Alerta térmico do regulador. | Média |
| 7 | 23 | 0x0080 | VR TDC. Limite de corrente sustentada do regulador. | Média |
| 8 | 24 | 0x0100 | Electrical Design Point / Other. Pode incluir ICCMax ou PL4. | Alta para o grupo. Baixa para a origem. |
| 9 | 25 | 0x0200 | Core Power Limiting em modelos que o definem. | Baixa neste SKU |
| 10 | 26 | 0x0400 | Package-level PL1. | Alta |
| 11 | 27 | 0x0800 | Package-level PL2. | Alta |
| 12 | 28 | 0x1000 | Max Turbo Limit. Atingiu o teto de razão turbo permitido. | Alta |
| 13 | 29 | 0x2000 | Turbo Transition Attenuation. Atenuação na transição de turbo. | Média |
| 2, 3, 14, 15 | 18, 19, 30, 31 | 0xC00C | Posições sem interpretação confirmada aqui. Preserve o bruto. | Indeterminada |

¹ Nomenclatura de referência do Intel SDM, vol. 4, entrada do MSR 0x64F. A presença de cada motivo depende do modelo e do tipo de núcleo. A edição específica de Raptor Lake-H não estava disponível para conferência local. O cabeçalho Linux confirma os endereços de core, graphics e ring em `/usr/src/linux-cachyos/arch/x86/include/asm/msr-index.h:566` e `:542`. A tabela acima vale apenas para o core. Cada sysctl pode rodar em outro núcleo e em outro instante. Para comparar estado e log de uma única amostra, extraia ambos de `perf_limit_reasons`.

## GDDV manual e estado do DPTF

| Nó em `kern.acernitro` | Comportamento |
|---|---|
| `idpf`, `caum` | Leitura de um byte sem sinal em EMBX+0xD2 e +0xD1, respectivamente. O mapa de 256 bytes em 0xFE708A00 usa somente leitura sem cache. −1 indica mapa indisponível ou serviço suspenso. |
| `gddv` | Ler devolve 0. Cada escrita de 1 por root avalia uma vez `\_SB.IETM.GDDV()` sob a trava ACPI. Outros valores retornam EINVAL. A automação (abaixo) também chama, só se IDPF não for 0x55. |
| `-acernitrogddvoff` | Boot-arg que recusa a escrita em `gddv` com EPERM. As leituras e os demais controles continuam disponíveis. O boot-arg global `-acernitroperfoff` continua desativando toda a árvore. |

GDDV muda a política de ventilação do firmware. Seleciona ODV0 e FANT conforme CAUM, envia EC6E(0x83) e grava IDPF=0x55. Não grava CAUM no AML desse método. O kext só lê EMBX. A busca no IOACPIPlane confere nome e UID IETM e aceita os HIDs INTC10A0 e INTC1041. Sem o dispositivo, a escrita retorna ENOENT e registra a falha. Sem EMBX ou durante suspensão, retorna EIO antes de chamar o método. Ver `acpi/SSDT1.dsl:158`, `:329`, `:2440` e `acpi/DSDT.dsl:28331`, `:28420`.

**Retorno do firmware.** Todos os ramos devolvem um Package com um Buffer. O tamanho declarado em bytes depende de três campos.

| PJID | VSID | CPUI | Bytes | Origem |
|---|---|---|---:|---|
| Qualquer | 1 ou 2 | Qualquer | 0x497 (1175) | `acpi/SSDT1.dsl:2480`, `:2636`, `:3270`, `:3426` |
| 0 | 3, 4 ou demais valores exceto 1 e 2 | Qualquer | 0x49C (1180) | `acpi/SSDT1.dsl:2792`, `:2949`, `:3106` |
| Diferente de 0 | 3 | 2 ou 3 | 0x549 (1353) | `acpi/SSDT1.dsl:3578` |
| Diferente de 0 | 3 | Demais valores | 0x49C (1180) | `acpi/SSDT1.dsl:3763` |
| Diferente de 0 | Demais valores exceto 1, 2 e 3 | Qualquer | 0x49C (1180) | `acpi/SSDT1.dsl:3921`, `:4078` |

IOLog registra IDPF e CAUM em decimal e PL1 MMIO em W antes e depois da chamada. O segundo registro inclui o IOReturn, a classe e a contagem do pacote (−1 se não for um array). Espera-se rc=0, OSArray e count=1. O kext libera o objeto sem acessar o Buffer. Falha na avaliação retorna EIO. Formato inesperado retorna EPROTO. Os efeitos do firmware podem já ter ocorrido mesmo se a escrita sysctl reportar erro.

## Modo de desempenho automático

Duas partes, as duas necessárias (detalhes em `docs/acer-manager/PL1-MACOS.md` e `XCPM.md`):

1. **Firmware:** `GDDV` (só se IDPF ≠ 0x55), `mode=1`, 2 s, `mode=4` → PL1 55 W (tau 56 s) e PL2 115 W no MSR 0x610 e no MMIO.
2. **macOS:** o XCPM pede `desired` baixo e EPP 128 e reescreve o 0x774 a cada ~4 s. Um timer (1 s) reaplica
   `desired`=0 e EPP=0 em cada núcleo reescrito; nos P-cores também sobe o `max` para 58 (≈ 4,6 GHz), limitado ao
   highest do 0x771. Mínimo intacto. É a única escrita em MSR do kext.

A automação roda só na tomada: no boot (+20 s), no wake (+3 s) e ao conectar o cabo (+3 s, bit 0 do EC +0x40, lido
pelo timer de 1 s). Na bateria registra `on battery, skipped`. Só conta como wake a volta de um sleep de verdade
(`setPowerState(0)` antes): a chamada inicial do macOS depois do `registerPowerDriver` só registra
`power on (initial), not a wake`. Eventos que caem juntos viram uma sequência só (`boot+wake`, `boot+ac`). Cedo no
boot o XCPM ainda não ligou o HWP (`IA32_PM_ENABLE` bit 0 = 0): o boost tenta de novo a cada 2 s por até 60 s.
Linha final: `autoperf <evento>: pl1_msr=55 W pl1_mmio=55 W idpf=85 hwpboost=1 pscale=1`.

| Nó em `kern.acernitro` | Valores | Desligar desde o boot |
|---|---|---|
| `autoperf` | 1 (padrão) / 0: automação no boot, wake e cabo | `-acernitroautooff` |
| `hwpboost` | 1 / 0: timer do 0x774; 0 para e restaura os valores guardados | `-acernitrohwpoff` |
| `hwpboost_ms` | 250–10000 ms (padrão 1000) | — |
| `hwpboost_count` | leitura: núcleos reescritos desde o boot | — |
| `pscale` | 1 (padrão) / 0: `max` 58 nos P-cores | `-acernitropscaleoff` |
| `log` | leitura: últimas 24 mensagens, com segundos desde o boot | — |
| `pl1_msr_raw`, `pl1_mmio_raw`, `pl1_msr_tau_ms`, `pl1_mmio_tau_ms` | leitura | — |
| `cpu_msrs`, `ec_dump` | leitura: MSRs por núcleo e a janela do EC | — |

Resultado neste notebook (Sequoia 15.8.4, na tomada): 35–39 W sustentados com o `hwpboost` (antes ~25 W); com o
`pscale`, P-cores a 4,5 GHz com 1 ou 12 núcleos ocupados e 43–45 W por ~15 s com os 12 threads.
