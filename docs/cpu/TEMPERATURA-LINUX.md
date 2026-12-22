# Temperatura, potência e ventoinhas no Linux (Acer Nitro ANV15-51, i5-13420H)

Medido em 2026-12-21 no CachyOS (kernel 7.3.8), com o Linuwu Sense (DKMS linuwu-sense 1.0) carregado.
Script: `carga-log.sh` (15 s parado, 2 min de `stress-ng --cpu 12 --cpu-method matrixprod`, 45 s esfriando,
uma linha a cada 5 s). Temperatura do pacote pelo `coretemp`. Temperatura do EC e ventoinhas pelo hwmon do
`acer-wmi`. Potência pela energia do RAPL (`intel-rapl:0`). Clock é a média do `scaling_cur_freq` dos 12 núcleos.

## Leituras sem carga

| Item | Valor |
|---|---|
| `sensors` | Pacote 50 °C, núcleos 45–48 °C, NVMe 43 °C, Wi-Fi 46 °C |
| Ventoinhas (hwmon do acer-wmi) | 2328 e 2055 RPM |
| `powerprofilesctl` | `balanced`, CpuDriver `intel_pstate`, PlatformDriver `placeholder` (não controla o modo da Acer) |
| Modo da Acer (`/sys/firmware/acpi/platform_profile`) | `balanced`. Opções: `low-power quiet balanced balanced-performance` |
| EPP (`energy_performance_preference`) | `balance_performance` |

### Limites de potência (`/sys/class/powercap`)

| Domínio | PL1 (long_term) | Janela PL1 | PL2 (short_term) | Pico |
|---|---|---|---|---|
| MSR `intel-rapl:0` | 55 W | 56 s | 115 W | 160 W |
| MMIO `intel-rapl-mmio:0` | **25 W** | 56 s | 115 W | 160 W |

O processador obedece ao menor dos dois. **No `balanced`, o PL1 efetivo é 25 W, o mesmo do macOS.** O limite de
25 W vem do firmware/EC (registrador MMIO do MCHBAR), não de uma falha do macOS.

## Teste 1: modo `balanced` (`carga-20261221-215416.csv`)

| Fase | Duração | Potência do pacote | Clock médio | Pacote | Ventoinhas (RPM) |
|---|---|---|---|---|---|
| Parado | 15 s | 6–7 W | 0,9–1,0 GHz | 46–47 °C | 2328 / 2053 |
| Carga, início | ~45 s | **39–41 W** | 3,4 GHz | 71 → **76 °C** | sobem para 3960–3985 / 3630 |
| Carga, sustentada | ~75 s | **25,0 W** (24,3–25,1) | 2,6–2,8 GHz | 61–65 °C | 3320–3340 / 2875–2890 |
| Resfriando | 45 s | 6 W | 0,8–1,2 GHz | 48–50 °C | 2520 / 2340, e 2330 / 2090 depois de ~35 s |

- **O EC acelera as ventoinhas no Linux.** Elas sobem de ~2330/2050 para ~3980/3630 RPM em ~10 s de carga.
  Quando a potência cai para 25 W, recuam para ~3330/2880. Voltam ao repouso ~35 s depois da carga.
- **Temperatura máxima: 76 °C** (pacote e EC), no início. Sustentada a 25 W: 61–65 °C. Longe do limite de 100 °C.
- **Potência sustentada: 25 W**, exatamente o PL1 do MMIO. A queda veio ~45 s depois de começar a carga, como
  prevê a janela de 56 s do PL1. Não houve limite térmico: a temperatura até caiu depois da queda.
- No início a CPU ficou em ~40 W a 3,4 GHz, bem abaixo do PL2 de 115 W. Nessa fase o limite parece ser o clock
  máximo com todos os núcleos ocupados, não a potência.

## Comparação com o macOS

| | Linux, `balanced` | macOS Sequoia |
|---|---|---|
| Potência sustentada | 25 W | ~25 W |
| Limite | PL1 do MMIO (25 W) | PL1 (~25 W) |
| Clock sustentado | **2,6–2,8 GHz** | **~1,7 GHz** |
| Temperatura | 61–65 °C sustentada, 76 °C de pico | não há leitura no macOS |

O limite é o mesmo nos dois sistemas: 25 W definidos pelo firmware. A diferença está no clock com a mesma
potência: o Linux faz ~1 GHz a mais com 25 W. Hipóteses, não verificadas: a forma como o macOS mede o clock
num processador híbrido, o gerenciamento de energia do macOS sem conhecer os núcleos E (CpuTopologyRebuild) ou
a tabela de frequências da SMBIOS MacBookPro16,1. A ventoinha do macOS ser fraca condiz com esses números: a
25 W, o Linux também deixa as ventoinhas em ~3300/2900 RPM, não no máximo.

## Teste 2: modo `balanced-performance` (`carga-20261221-220026.csv`)

Modo trocado pelo Linuwu Sense com `echo balanced-performance | sudo tee /sys/firmware/acpi/platform_profile`.
Ventoinhas sempre no automático (nenhuma escrita em `fan_speed`).

| Fase | Potência do pacote | Clock médio | Pacote | Ventoinhas (RPM) |
|---|---|---|---|---|
| Parado | 6 W | 0,9 GHz | 46–47 °C | 2986 / 2629 |
| Carga, 2 min inteiros | **39 W** (38,8–39,4) | **3,4 GHz** | 68–**75 °C** | 5570–5630 / 5360–5445, e 6000–6534 / 5780–6160 no fim |
| Resfriando | 5 W | 0,9–1,1 GHz | 45–48 °C | 6534 → 3040 / 2705 em ~15 s, 2722 / 2573 no fim |

## Comparação `balanced` × `balanced-performance`

| | `balanced` | `balanced-performance` |
|---|---|---|
| PL1 MSR | 55 W | 55 W |
| PL1 MMIO | **25 W** | **55 W** |
| PL2 (MSR e MMIO) | 115 W | 115 W |
| Potência sustentada | 25 W (depois de ~45 s a 40 W) | **39 W durante os 2 min** |
| Clock sustentado | 2,6–2,8 GHz | **3,4 GHz** |
| Temperatura máxima | 76 °C (início) | 75 °C |
| Temperatura sustentada | 61–65 °C | 73–75 °C |
| Ventoinhas em carga | ~3980/3630, depois ~3330/2880 | ~5600/5400, até 6534/6160 |
| Ventoinhas paradas | ~2330/2050 | ~2990/2630 |

- **O modo muda o PL1 do MMIO:** de 25 W para 55 W. É esse limite do firmware que segurava o `balanced`.
- No `balanced-performance` a CPU nem chega ao PL1: fica em ~39 W, presa no clock máximo com todos os núcleos
  ocupados (3,4 GHz em média). Não há limite térmico: 75 °C, longe dos 100 °C.
- O EC usa outra curva de ventoinha: ~40 % mais rotação com carga e um pouco mais parada. A temperatura fica
  quase igual à do `balanced` no pico, com ~14 W a mais de potência.

## Onde o modo fica guardado e se sobrevive ao reboot

No ANV15-51, o Linuwu Sense usa o caminho WMI (`quirk_acer_nitro`, `linuwu_sense.c:864`), não a escrita direta
no EC, que é só do ANV15-52:

1. **Gravar:** `WMBH` ID 16h com `[0B, modo]` (`balanced`=01, `balanced-performance`=04). O AML (`SSDT10.dsl:4555`)
   chama `WSMI`, que entrega o pedido ao **manipulador SMI do firmware** (código da BIOS, fora do ACPI). É o SMI
   que fala com o EC e reprograma o PL1 do MMIO (visto no teste: 25 → 55 W). O AML também atualiza o DPTF
   (`ODV0`) e o orçamento da RTX (`NPCF`), mas isso não grava nada permanente.
2. **Ler:** `WMBH` ID 17h, também pelo SMI. O driver não guarda o modo nem o reaplica ao carregar. O que o
   Linux mostra depois do boot é o que o firmware informa.
3. **No EC:** o byte `CAUM` da memória compartilhada do EC (`EMBX`, 0xFE708A00 + 0xD1, `DSDT.dsl:28420`) guarda o
   modo atual. O `_WAK` (`DSDT.dsl:29411`) e o `GDDV` do DPTF (`SSDT1.dsl:2442`) o leem para escolher a tabela da
   ventoinha (`FANT`). Por isso o modo **sobrevive ao sleep**.
4. **Reboot:** o ACPI não mostra se o SMI salva o modo numa variável da BIOS ou só na RAM do EC. A RAM do EC
   costuma continuar alimentada num reboot a quente, mas o POST da BIOS pode reprogramar o PL1. **Pela análise
   estática não dá para afirmar.** Só o teste responde.

## Como conferir no macOS se o modo continua valendo

O macOS não tem como ler o modo, mas os efeitos são medíveis:
- **Ventoinha parada mais alta** (~2990/2630 RPM no `balanced-performance` contra ~2330/2050 no `balanced`).
  Sem leitura no macOS, só dá para perceber de ouvido.
- **Potência sustentada:** com carga em todos os núcleos por mais de 1 minuto, ~39 W e ~3,4 GHz indicam
  `balanced-performance`. ~25 W depois de ~45 s indicam que voltou ao `balanced`.

Comandos no Terminal do macOS (o `powermetrics` mede a potência do pacote pelo modelo de energia da Intel):
```sh
for i in $(seq 12); do yes > /dev/null & done
sudo powermetrics --samplers cpu_power -i 10000 -n 9 | grep -E 'Package Power|CPU Average frequency|Intel energy'
killall yes
```

Para voltar ao `balanced` no Linux:
```sh
echo balanced | sudo tee /sys/firmware/acpi/platform_profile
```
