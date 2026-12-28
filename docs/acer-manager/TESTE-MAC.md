# Teste no macOS: SSDT-ACERPERF v2 e SMCAcerNitro 1.0.0 (correção de 2026-12-21)

EFI a gravar para este teste: `~/Documentos/EFI-pendrive-kext2-2026-12-21` (inclui `revpatch=sbvmm,cpuname`).
Sempre com o **carregador ligado**: a SSDT só age no carregador.

## 1. No Linux, antes de ir para o macOS
Volta o modo para `balanced`, para o teste começar do estado conhecido:
```sh
echo balanced | sudo tee /sys/firmware/acpi/platform_profile
cat /sys/class/powercap/intel-rapl-mmio:0/constraint_0_power_limit_uw   # esperado: 25000000
```
Reinicia e escolhe o macOS no OpenCore.

## 2. O kext carregou? O que ele publica?
```sh
kmutil showloaded --list-only | grep -i -E 'acernitro|VirtualSMC'
log show --last boot --predicate 'eventMessage CONTAINS "acernitro"' | tail -20
```
Esperado: uma linha `local.acernitro.SMCAcerNitro (1.0.0)`. Keys publicadas: `FNum`=2, `F0Ac` e `F1Ac`
(ventoinhas, RPM), `TC0P` (CPU segundo o EC, °C) e `TG0P` (GPU, °C; 0 com a RTX parada).

Confira as nove chaves com o smcread do VirtualSMC.

```sh
smcread -s | grep -aE '^\[(F[01](Ac|Mn|Mx)|FNum|TC0P|TG0P)\]'
```

Espere `flt ` com comprimento 4 nas seis chaves de ventoinha. Em ambas, `Mn` deve mostrar `00000000` (0 RPM) e `Mx`, `0060EA45` (7500 RPM). `Ac` varia com a rotação. Confira que `TC0P` e `TG0P` retornam dois bytes em `sp78` e que `FNum` retorna `02`.

## 3. A SSDT rodou? (status no `_UID` do APRF)

```sh
ioreg -p IOACPIPlane -n APRF -r -d 1 -l -w 0 | grep -E 'APRF|"_UID"'
```

Leia o `_UID` em decimal. Os bits 0, 1, 2 e 3 indicam, respectivamente, que a SSDT rodou, detectou Darwin, detectou o carregador e chamou WMBH. Os bits 8–15 guardam o primeiro byte da resposta no boot. Os bits 16–23 contam as chamadas de reaplicação no wake. Antes do primeiro repouso, o esperado é **15** (`0xF`), com os quatro indicadores ativos, resposta zero e nenhuma reaplicação.

## 4. Potência com carga
```sh
for i in $(seq 12); do yes > /dev/null & done
sudo powermetrics --samplers cpu_power -i 10000 -n 9 | grep -E 'Intel energy|CPU Average frequency'
killall yes
```
Olhe as últimas medições (depois de 1 minuto): **~39 W** = modo de desempenho valendo. **~25 W** = `balanced`.

## 5. Stats
`brew install --cask stats`. Em Sensors devem aparecer as duas ventoinhas (~2300–2600 RPM parado), a CPU do EC
(`TC0P`) e a GPU (`TG0P`). Compare com o Linux: CPU parada ~42–47 °C.

## 6. Sleep de 2 minutos
Com o carregador ligado e os processos `yes` já encerrados, escolha Menu Apple > Repouso. Aguarde dois minutos e acorde o Nitro.

1. Repita o comando `ioreg` da etapa 3. Partindo de 15, espere **65551** (`0x1000F`) se `_SI._SST` chamou a reaplicação uma vez. O contador registra a chamada. O byte de resposta continua sendo o do boot.
2. Repita o bloco inteiro da etapa 4 (`yes`, `powermetrics`, `killall yes`). Compare as últimas amostras antes e depois. Cerca de 39 W é compatível com o perfil de desempenho e cerca de 25 W, com o perfil balanced.
3. Repita o `smcread` da etapa 2 e confira que as leituras de RPM e temperatura acompanham a carga. Para comparar os RPM com o consumidor do macOS, use `sudo powermetrics --samplers smc -i 1000 -n 3` e confira a linha de fan.

## 7. Se o boot travar ou der kernel panic
1. O menu do OpenCore não permite editar os boot-args, então o `-acernitrooff` não dá para usar ali. Vá direto para o passo 2, pelo Linux.
2. Se não resolver, no Linux grava a EFI de emergência (SSDT e kext desligados):
```sh
udisksctl mount -b /dev/sda1
cp ~/Documentos/EFI-pendrive-sem-acer-2026-12-21/EFI/OC/config.plist /run/media/$USER/OPENCORE/EFI/OC/config.plist
sync; udisksctl unmount -b /dev/sda1
```
3. Backup da EFI imediatamente anterior ao kext2: `~/Documentos/EFI-pendrive-antes-kext2-2026-12-21`.

---

# Etapa 2: modo de desempenho pelo kext (`kern.acernitro.perf`)

EFI a gravar: `~/Documentos/EFI-pendrive-perfkext-2026-12-21`. A SSDT-ACERPERF está **desligada** nela, então o
modo só muda quando você chamar o sysctl. O kext não faz nada sozinho nesta etapa.
Análise do porquê: `PL1-MACOS.md`.

1. Liga o notebook **na tomada** e não tira o carregador durante o teste (tirar e pôr já reprograma o PL1 e
   estraga a medição).
2. Mede com carga. O esperado é **~25 W**:
   ```sh
   for i in $(seq 12); do yes > /dev/null & done
   sudo powermetrics --samplers cpu_power -i 10000 -n 9 | grep -E 'Intel energy|CPU Average frequency'
   killall yes
   ```
3. Pede o modo de desempenho:
   ```sh
   sudo sysctl -w kern.acernitro.perf=1
   ```
4. Mede de novo (mesmos comandos do passo 2). O esperado é **acima de 30 W**.
   - Se continuar em ~25 W, tenta a alternativa, que troca para balanced e volta para performance:
     ```sh
     sudo sysctl -w kern.acernitro.perf=2
     ```
     e mede outra vez.
5. Lê o que o firmware respondeu:
   ```sh
   log show --last boot --predicate 'eventMessage CONTAINS "acernitro"' | tail -20
   sysctl kern.acernitro.perf
   ```
   No log, `rc=0x0` e `value=0x0` = o firmware aceitou. O `sysctl kern.acernitro.perf` mostra o último valor
   devolvido (`-1` = ainda não foi chamado).
   Se `sysctl: unknown oid`, o kext não registrou o sysctl (ou o boot-arg `-acernitroperfoff` está ativo).

Resultado que interessa: a potência do passo 2, a do passo 4 (com `perf=1` e, se usou, `perf=2`) e as linhas do log.

## Se o boot travar
O menu do OpenCore não edita boot-args. No Linux, grava a EFI de emergência (SSDT e kext desligados):
```sh
udisksctl mount -b /dev/sda1
cp ~/Documentos/EFI-pendrive-sem-acer-2026-12-21/EFI/OC/config.plist /run/media/$USER/OPENCORE/EFI/OC/config.plist
sync; udisksctl unmount -b /dev/sda1
```
Volta total ao estado anterior: `~/Documentos/EFI-pendrive-antes-perfkext-2026-12-21`.


## Etapa 3: funções do DAMX no kext

EFI para gravar: `EFI-pendrive-damx-2026-12-22` (só o SMCAcerNitro.kext mudou; o config.plist é o mesmo).
Todos os comandos precisam de `sudo`. Cada escrita aparece no log:
```sh
log show --last boot --predicate 'eventMessage CONTAINS "acernitro"' | tail -30
```
Lista tudo (controles e sensores):
```sh
sysctl kern.acernitro
```
Se não listar nada, o kext não registrou os sysctl (ou `-acernitroperfoff` está ativo).

**Avisos**
- Ventoinhas: piso de 30% (1 a 29 vira 30), watchdog de 120 s (volta para auto sem escrita) e auto ao dormir e ao desligar.

Testes, um por vez. Anote o que o `sysctl` devolve e o que o log mostra (`rc=0x0` = firmware aceitou).

1. **mode**: `sudo sysctl -w kern.acernitro.mode=0`, depois `=1`, depois `=4`. Esperado: o perfil muda (potência e ventoinhas). Confira em `powermetrics --samplers cpu_power -n 1` ou no Stats. `sysctl kern.acernitro.mode` devolve o último valor.
2. **fan**: `sudo sysctl -w kern.acernitro.fan=1`. Esperado: as duas ventoinhas sobem para o máximo (Stats ou `sysctl kern.acernitro.fan0_rpm kern.acernitro.fan1_rpm`). Volte com `=0`. Se o máximo e o auto vierem trocados, pare e avise: o código segue os valores do Linuwu (`0x820009` máx., `0x410009` auto).
3. **fan manual**: `sudo sysctl -w kern.acernitro.fan_cpu=50 kern.acernitro.fan_gpu=50 kern.acernitro.fan=2`. Esperado: RPM em torno de 50% nas duas. Teste `fan_cpu=10`: deve virar 30 (`sysctl kern.acernitro.fan_cpu`). Espere 2 minutos sem escrever: o log mostra `fan back to auto: watchdog 120 s` e `fan` volta a 0. Teste também fechar a tampa (dormir) e acordar: `fan` deve estar 0.
4. **battlimit**: `sudo sysctl -w kern.acernitro.battlimit=1`, depois `sysctl kern.acernitro.battlimit` (esperado 1, lido do firmware). Com carregador ligado, a bateria deve parar de carregar em cerca de 80%. Desligue com `=0`.
6. **usbcharge**: `sudo sysctl -w kern.acernitro.usbcharge=30`, depois `10`, `20`, `0`. Desligue o notebook (ou durma) e ligue um celular na porta USB. Esperado: carrega com 10, 20 e 30 e não carrega com 0. `sysctl kern.acernitro.usbcharge` devolve o valor.
7. **kbtimeout**: `sudo sysctl -w kern.acernitro.kbtimeout=1`. Esperado: o teclado apaga depois de 30 s sem uso. Desligue com `=0`.
8. **sensores**: `sysctl kern.acernitro.fan0_rpm kern.acernitro.fan1_rpm kern.acernitro.cpu_temp kern.acernitro.gpu_temp kern.acernitro.ac`. Esperado: RPM e °C iguais ao Stats. `ac` = 1 com o carregador ligado e 0 na bateria.

**Emergência:** se o boot falhar ou algo se comportar mal, grave a EFI `EFI-pendrive-sem-acer-2026-12-21` pelo Linux (o menu do OpenCore não edita boot-args):
```sh
udisksctl mount -b /dev/sda1
cp ~/Documentos/EFI-pendrive-sem-acer-2026-12-21/EFI/OC/config.plist /run/media/$USER/OPENCORE/EFI/OC/config.plist
sync; udisksctl unmount -b /dev/sda1
```

---

# Etapa 4: diagnóstico do PL1

Duas EFIs, testar **uma de cada vez**, sempre na tomada:
- **A** `~/Documentos/EFI-pendrive-pl1diag-2026-12-22`: o kext atual + leitura dos limites de potência. Nada mais muda.
- **B** `~/Documentos/EFI-pendrive-pl1xosi-2026-12-22`: a A + `SSDT-XOSI-2015`. Faz o firmware achar que o sistema
  é "Windows 2015" só nessa pergunta. Com isso o `OSYS` sobe de 0x03E8 para 0x07DF e o firmware desliga o caminho
  `GUAM`/`SPL1`, que corta o PL1 do MMIO. Motivo: `PL1-MACOS.md`, Rodada 2.

## Leituras novas (só leitura)
```sh
sysctl kern.acernitro.pl1_msr kern.acernitro.pl1_mmio kern.acernitro.pl2_msr kern.acernitro.pl2_mmio
```
Em watts. `-1` = não conseguiu ler.

## Teste (A, depois B)
1. Logo depois do boot, sem carga: anote os quatro limites.
2. Com carga: `for i in $(seq 12); do yes > /dev/null & done`, depois
   `sudo powermetrics --samplers cpu_power -i 10000 -n 9 | grep -E 'Intel energy|CPU Average frequency'` e leia os limites
   de novo. `killall yes` no fim.
3. `sudo sysctl -w kern.acernitro.mode=4`, leia os limites e meça com carga de novo.
4. Tire e recoloque o carregador. Leia os limites e meça de novo.

## Como ler
| O que aparece | Conclusão |
|---|---|
| `pl1_mmio` = 25 e `pl1_msr` = 55 | O limite que segura é o do MMIO (firmware/ACPI). |
| `pl1_mmio` sobe para 55 depois do `mode=4` | O kext funciona; se a potência não sobe, o limite está em outro lugar. |
| `pl1_mmio` só sobe depois do carregador | O evento do carregador é quem regrava. |
| `pl1_msr` baixo (25 ou menos) | O macOS (XCPM) ou o firmware mexe no MSR. |
| Na **B**, `mode=4` sobe o `pl1_mmio` e a potência | Era o `OSYS`/`GUAM`. |

## Riscos da B
O `OSYS` é global. Com 0x07DF o firmware também muda caminhos de sleep (Modern Standby), gráficos e HWP.
Confira na B: tela e brilho, touchpad, USB, Wi-Fi e um sleep curto. Se algo quebrar, volte para a A.

## Emergência
O menu do OpenCore não edita boot-args. No Linux, grave a EFI de emergência:
```sh
udisksctl mount -b /dev/sda1
cp ~/Documentos/EFI-pendrive-sem-acer-2026-12-21/EFI/OC/config.plist /run/media/$USER/OPENCORE/EFI/OC/config.plist
sync; udisksctl unmount -b /dev/sda1
```
Volta total: `~/Documentos/EFI-pendrive-antes-pl1-2026-12-22`.

## Etapa 5: limites além do PL1

Use a EFI local `~/Documentos/EFI-pendrive-limites-2026-12-22`. Nela o kext está habilitado e a SSDT-ACERPERF está desabilitada. Comece logo após o boot. Mantenha o mesmo perfil, as mesmas 12 cargas e o mesmo carregador durante a comparação. Anote o tipo de conector e os watts impressos na fonte.

**Terminal 1, carga contínua.** Deixe o terminal aberto. Pressione Enter apenas ao terminar todas as fases. Isso encerra só os 12 processos iniciados pelo teste.

```sh
/bin/bash -c '
  pids=()
  trap '\''kill "${pids[@]}" 2>/dev/null; wait'\'' EXIT
  trap "exit 130" INT TERM HUP
  for ((i=0; i<12; i++)); do yes >/dev/null & pids+=("$!"); done
  read -r -p "Enter encerra a carga: "
'
```

**Terminal 2, consumo.** Em um terminal do macOS já autorizado a usar `powermetrics` como root, rode `powermetrics --samplers cpu_power -i 2000`. Registre a linha `Intel energy` e a frequência nas mesmas janelas das leituras. Encerre com Ctrl+C ao fim.

**Terminal 3, diagnósticos.** `sysctl kern.acernitro` lista a árvore completa, incluindo todos os nós novos. A enumeração integral também consulta os controles antigos battlimit, usbcharge e kbtimeout via WMI/SMI, com efeitos internos opacos (`acpi/SSDT10.dsl:4023`, `:4094`). Para manter este ensaio estritamente em leituras de registradores e evitar que uma consulta WMI altere o resultado, use esta seleção completa dos diagnósticos:

```sh
amostra() {
  date '+%H:%M:%S'
  pmset -g batt
  sysctl kern.acernitro.ac kern.acernitro.btst kern.acernitro.actp_raw \
    kern.acernitro.battery_state kern.acernitro.cpu_temp \
    kern.acernitro.pl1_msr kern.acernitro.pl2_msr \
    kern.acernitro.pl1_mmio kern.acernitro.pl2_mmio \
    kern.acernitro.pl1_msr_enable kern.acernitro.pl2_msr_enable kern.acernitro.pkg_msr_lock \
    kern.acernitro.perf_limit_reasons kern.acernitro.perf_limit_status kern.acernitro.perf_limit_log \
    kern.acernitro.gfx_perf_limit_reasons kern.acernitro.ring_perf_limit_reasons \
    kern.acernitro.psys_pl1 kern.acernitro.psys_pl1_enable \
    kern.acernitro.psys_pl2 kern.acernitro.psys_pl2_enable kern.acernitro.pl4
}
```

1. **Patamar preso.** Sob carga estável e com a fonte ligada, rode `amostra` várias vezes durante 60 s. Registre os ~19–24 W efetivamente medidos, a porcentagem e o estado da bateria. Se o boot já entregar ~34 W, marque essa fase como não reproduzida. Se começar na bateria, capture também os 11–13 W e a primeira conexão antes de chamar qualquer conexão de reconexão.
2. **Reconexão.** Sem interromper a carga, tire o carregador, rode `amostra`, reconecte e repita a leitura imediatamente e após 5, 30 e 60 s. Anote a potência de pacote sustentada e se a bateria continua carregando.
3. **Segunda reconexão.** Se continuar preso, repita o mesmo ciclo. Identifique em qual transição a potência chegou a ~34 W. Registre também qualquer mudança anterior em btst, actp_raw, estado da bateria ou motivo de limitação. Evite qualquer escrita sysctl durante a série.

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

Para obter as duas máscaras **da mesma leitura** no terminal:

```sh
r=$(sysctl -n kern.acernitro.perf_limit_reasons) &&
  if [ "$r" != -1 ]; then
    printf 'status=0x%04x log=0x%04x\n' "$((r & 65535))" "$(((r >> 16) & 65535))"
  fi
```

- Um estado 0x0100 repetido só no patamar preso aponta para limitação elétrica. Sozinho, não separa ICCMax, PL4 e outros limites. Se 0x0001/0x0002 ou 0x0040 predominarem, confira temperatura e alimentação. Um PROCHOT externo pode ocorrer mesmo com a CPU fria.
- Se aparecerem 0x0400/0x0800, confronte PL1/PL2 com os limites de pacote MSR e MMIO e os enables. Um log de PL1 com estado de PL1 zero pode ser anterior ao teste. Max Turbo isolado também ocorre em operação normal.
- Compare Psys somente quando o enable correspondente for 1. É orçamento da **plataforma**, incluindo consumidores fora do pacote. Um valor programado com enable 0 não impõe esse teto. PL4 expressa **pico** em watts. Uma mudança de PL4 junto com EDP e potência é uma pista. Um pico de 160 W, por exemplo, não prevê consumo sustentado de 160 W. Nenhuma dessas leituras mede ICCMax ou corrente entregue à bateria.
- Se nenhum registro variar, registre esse resultado. Um limite de corrente, sinal externo, mudança de orçamento do EC ou política de frequência pode não alterar os MSRs expostos. Um código ACTP diferente é apenas evidência de transição. Zero válido, bit de enable zero e −1 (leitura indisponível) são observações distintas.

**Emergência.** Se o Sequoia deixar de iniciar, entre pelo Linux e restaure a pasta EFI completa de `~/Documentos/EFI-pendrive-sem-acer-2026-12-21` na partição EFI correta do pendrive. Essa cópia tem o kext e a SSDT-ACERPERF desativados. O menu do OpenCore não edita boot-args. A cópia imediatamente anterior a esta etapa é `~/Documentos/EFI-pendrive-antes-limites-2026-12-22`.

## Etapa 6: GDDV manual

Use `~/Documentos/EFI-pendrive-gddv-2026-12-22`. Inicie o Sequoia na tomada. Mantenha o carregador conectado e as ventoinhas em automático. Os comandos com sudo abaixo são para o teste posterior no macOS.

1. Rode a leitura inicial. Anote IDPF, CAUM e PL1 MMIO. Uma leitura de `gddv` deve devolver 0. Se IDPF já for 85 no patamar baixo, o valor 0 não explica esse caso.

   ```sh
   sysctl kern.acernitro.idpf kern.acernitro.caum kern.acernitro.pl1_mmio kern.acernitro.gddv
   ```

2. Inicie os 12 processos `yes` com o bloco do Terminal 1 da Etapa 5. Mantenha-os ativos durante toda a série. Em outro terminal, rode `sudo powermetrics --samplers cpu_power -i 2000`. Registre a linha `Intel energy` e a frequência por 60 s antes de cada comparação. Anote se reproduziu os 19–24 W.
3. Com a potência estabilizada, execute **uma vez**. Repita a leitura e registre a potência por 60 s antes de mudar o modo.

   ```sh
   sudo sysctl -w kern.acernitro.gddv=1
   sysctl kern.acernitro.idpf kern.acernitro.caum kern.acernitro.pl1_mmio
   ```

   Esperado após a chamada: IDPF=85 (0x55). O zero na leitura de `gddv` é normal. Se houver erro, confira o log e as leituras antes de interpretar o resultado. Evite repetir a escrita para obter o log.
4. Rode `sudo sysctl -w kern.acernitro.mode=4`. Repita as três leituras e a medição de 60 s sem mexer no cabo. Se precisar testar uma transição real, rode `sudo sysctl -w kern.acernitro.mode=1` e depois `sudo sysctl -w kern.acernitro.mode=4`. Registre essa fase à parte. Uma subida só depois do modo distingue os dois eventos. Mesmo que a potência suba após GDDV sozinho, o método também alterou FANT e ODV0.
5. Confira as duas mensagens e os valores antes/depois. Anote rc, tipo e contagem. Encerre `powermetrics` com Ctrl+C e pressione Enter no terminal da carga.

   ```sh
   log show --last boot --style compact --predicate 'process == "kernel" AND eventMessage CONTAINS[c] "acernitro" AND eventMessage CONTAINS[c] "GDDV"'
   ```

**Emergência.** Se o boot falhar, entre pelo Linux e grave a EFI completa de `~/Documentos/EFI-pendrive-sem-acer-2026-12-21` na partição EFI correta do pendrive. O menu do OpenCore não edita boot-args. Para bloquear só a chamada manual em um boot futuro, use `-acernitrogddvoff`.

---

# Etapa 7: HWP e XCPM (EFI-pendrive-hwp-2026-12-22)

Novo `sysctl kern.acernitro.cpu_msrs` (só leitura): uma linha por CPU, com tipo (P/E), `pm_en` (HWP ligado),
`hwp_cap` (maior/garantido/mais eficiente/menor ratio), `hwp_req` (mínimo/máximo/desejado/EPP), `hwp_req_pkg`,
`epb`, ratio de `perf_status` e `perf_ctl`, e a frequência efetiva (APERF/MPERF, janela de 20 ms).
A primeira linha mostra o clock base, o `TURBO_RATIO_LIMIT` e se o turbo está desligado.

1. Na tomada, potência presa: carga `yes` x12. Com a carga rodando:
   ```sh
   sysctl -n kern.acernitro.cpu_msrs
   sysctl machdep.xcpm 2>/dev/null | head -20
   pmset -g; pmset -g batt
   ioreg -rn AppleSmartBattery | grep -E '"ExternalConnected"|"IsCharging"|"AdapterDetails"'
   ```
   E o `powermetrics` de sempre.
2. Tire e reconecte o cabo. Com a carga rodando e a potência solta (~34 W), repita tudo.
3. `killall yes`.

Como ler: compare as duas leituras.
- `hwp_req` máximo ou EPP mudam entre as duas → é o macOS (XCPM) quem segura. EPP alto (128 ou mais) = economia.
- `hwp_req` igual mas `eff_mhz` diferente → o limite está fora do HWP.
- `epb` muda → o macOS mudou o viés de energia.

Emergência: gravar `EFI-pendrive-sem-acer-2026-12-21` pelo Linux (Etapa 7 do início deste arquivo).

Leituras extras da Etapa 7 (nas duas situações, presa e solta):
```sh
pmset -g ps
sysctl machdep.xcpm.vectors_loaded_count machdep.xcpm.mode 2>/dev/null
ioreg -rn IOPMrootDomain | grep -iE 'AC|PowerSource' | head
```
- `ExternalConnected` = Yes já com a potência presa → o macOS sabe que está na tomada; a causa é EPP/HWP.
- `vectors_loaded_count` = 0 → o X86PlatformPlugin não carregou os vetores de frequência (caminho CPUFriend).
Detalhes: `XCPM.md`.

## Etapa 8: simular o cabo (acpulse), na mesma EFI

`sudo sysctl -w kern.acernitro.acpulse=1` manda ao macOS o mesmo aviso que o SMCBatteryManager manda quando o cabo
sai e volta: "adaptador desconectado", 2 s, "adaptador conectado". Não escreve em hardware. Só aceita se o EC diz
que o carregador está ligado. `-acernitroacoff` desliga só isso.

1. Na tomada, potência presa (~21–24 W com `yes` x12 e `powermetrics`).
2. `sudo sysctl -w kern.acernitro.acpulse=1`.
3. Mede de novo, sem mexer no cabo. Esperado: ~33–38 W, como no cabo.
4. Se não subir, roda mais uma vez (o cabo às vezes precisava de duas).
5. `log show --last boot --predicate 'eventMessage CONTAINS "acernitro"' | tail -20`.

---

# Etapa 9: EC e notificações do HWP (EFI-pendrive-ec-2026-12-22)

Antes de tudo, na tomada, faça a parte 1 (sem ela o cabo não solta):
```sh
sudo sysctl -w kern.acernitro.gddv=1
sudo sysctl -w kern.acernitro.mode=1
sleep 2
sudo sysctl -w kern.acernitro.mode=4
```
Depois do cabo, espere 15 s antes de medir. Diferenças: `diff ~/presa-msrs.txt ~/solta-msrs.txt` (idem `-ec` e `-reasons`).
Depois siga os passos abaixo. (O `acpulse` já foi testado depois da parte 1 e não soltou: ~21,6 → ~22,5 W.)

Novos (só leitura): `cpu_msrs` ganhou `hwp_int` (0x773) e `hwp_status` (0x777) por CPU, e `ec_dump` mostra a janela
inteira do EC (0xFE708500, 256 bytes em hexadecimal).

1. Na tomada, potência presa, com `yes` x12 rodando:
   ```sh
   sysctl -n kern.acernitro.cpu_msrs > ~/presa-msrs.txt
   sysctl -n kern.acernitro.ec_dump > ~/presa-ec.txt
   sysctl kern.acernitro.perf_limit_reasons kern.acernitro.ring_perf_limit_reasons kern.acernitro.gfx_perf_limit_reasons
   ```
2. Tire e reconecte o cabo. Com a carga ainda rodando e a potência solta (~35 W), repita salvando em `~/solta-*.txt`.
3. `killall yes`. Mande os quatro arquivos e as leituras.

O que procurar:
- `hwp_status` bit 0 (mudança de desempenho garantido) ou bit 2 (excursão ao mínimo) ligado só depois do cabo →
  o XCPM está reagindo à notificação do HWP.
- `hwp_int` = 0 → as notificações do HWP estão desligadas; o XCPM não usa essa via.
- Bytes do `ec_dump` que mudam entre presa e solta (além de ventoinha e temperatura) → o que o EC guarda da troca.

---

# Etapa 10: topologia da CPU (um boot só por variante)

| EFI | O que muda | O macOS deve ver |
|---|---|---|
| `EFI-pendrive-topoA-2026-12-22` | CpuTopologyRebuild e o patch de HT desligados | 12 núcleos, 12 threads (todos iguais) |
| `EFI-pendrive-topoB-2026-12-22` | CpuTopologyRebuild com `ctrsmt=off` (patch de HT mantido) | 8 núcleos, 12 threads (4 P com HT + 4 E separados) |
Hoje (padrão do CpuTopologyRebuild): 4 núcleos, 12 threads (E-cores como threads extras dos P-cores).

O `Cpuid1Data` (byte 6 = 0x80) fica nas duas: ele corrige o travamento do `EXITBS:START`, que vem do
`ProvideCurrentCpuInfo`, não do CpuTopologyRebuild.

Teste (começar pela A), na tomada, sem mexer no cabo:
1. `sysctl hw.physicalcpu hw.logicalcpu machdep.cpu.core_count machdep.cpu.thread_count`
2. Parte 1 do firmware:
   ```sh
   sudo sysctl -w kern.acernitro.gddv=1
   sudo sysctl -w kern.acernitro.mode=1
   sleep 2
   sudo sysctl -w kern.acernitro.mode=4
   ```
3. Carga: `for i in $(seq 12); do yes > /dev/null & done`
4. `sudo powermetrics --samplers cpu_power -i 10000 -n 3 | grep 'Intel energy'`
5. `sysctl -n kern.acernitro.cpu_msrs > ~/topoA-msrs.txt` (núcleo, tipo, frequência e `desired` de cada um).
6. `killall yes`. Mande a potência e o arquivo.

Esperado se a hipótese estiver certa: ~35 W e `desired` 46 em quase todos os núcleos, sem mexer no cabo.

Riscos: na A, desempenho por núcleo pode cair (o macOS trata as 12 threads como núcleos iguais); na B, o README
do CpuTopologyRebuild diz que o desempenho "piora". Boot com `-v` pode falhar aleatoriamente com o
CpuTopologyRebuild (B). Sleep não foi testado em nenhuma. Volta: gravar `EFI-pendrive-antes-topologia-2026-12-22`
pelo Linux; emergência: `EFI-pendrive-sem-acer-2026-12-21`.

---

# Etapa 11: opção C manual (EFI-pendrive-hwpboost-2026-12-22)

`sudo sysctl -w kern.acernitro.hwpboost=1` escreve uma vez, em cada núcleo com HWP ligado, só o MSR 0x774:
`desired` = 0 (o núcleo escolhe o clock) e EPP = 0. Mínimo, máximo e os outros bits ficam. Antes da primeira
escrita guarda o valor de cada núcleo; `hwpboost=0` restaura. O log mostra antes, depois, +1 s e +5 s.
`-acernitrohwpoff` desliga só isso. Nada automático.
Leituras novas (só leitura) no `cpu_msrs`: `therm_status` (0x19C) e `therm_int` (0x19B) por núcleo; na primeira
linha `pkg_therm_status` (0x1B1), `pkg_therm_int` (0x1B2) e `pkg_mw` (potência do pacote pelo 0x611, janela de 20 ms).

1. Na tomada, sem mexer no cabo, parte 1:
   ```sh
   sudo sysctl -w kern.acernitro.gddv=1
   sudo sysctl -w kern.acernitro.mode=1
   sleep 2
   sudo sysctl -w kern.acernitro.mode=4
   ```
2. Carga: `for i in $(seq 12); do yes > /dev/null & done`
3. Presa: `sudo powermetrics --samplers cpu_power -i 10000 -n 2 | grep 'Intel energy'` e
   `sysctl -n kern.acernitro.cpu_msrs > ~/c-antes.txt`
4. `sudo sysctl -w kern.acernitro.hwpboost=1` (demora ~5 s: ele espera para ler de novo).
5. Mede de novo e `sysctl -n kern.acernitro.cpu_msrs > ~/c-depois.txt`. Repita a medição depois de 30 s.
6. `log show --last 5m --predicate 'eventMessage CONTAINS "hwpboost"'`
7. `sudo sysctl -w kern.acernitro.hwpboost=0` e `killall yes`.

Como ler: se `+1s`/`+5s` voltam ao `desired`/EPP de antes, o macOS sobrescreve. Se a potência sobe e fica, a opção C
resolve a parte 2. Riscos: mais calor e consumo com a carga; o restore volta o valor guardado.
Emergência: gravar `EFI-pendrive-sem-acer-2026-12-21` pelo Linux.

---

# Etapa 12: hwpboost periódico (EFI-pendrive-hwptimer-2026-12-22)

- `kern.acernitro.hwpboost`: lê o estado real (0/1). `=1` aplica já e liga um timer que reaplica `desired`=0 e
  EPP=0 só nos núcleos que o macOS reescreveu (mín./máx. intactos). `=0` para o timer e restaura os valores guardados.
- `kern.acernitro.hwpboost_ms`: intervalo, 250–10000 ms (padrão 1000).
- `kern.acernitro.hwpboost_count`: quantos núcleos foram reescritos desde o boot.
- Para no sleep e volta no wake se estava ligado. Não liga sozinho no boot. `-acernitrohwpoff` desliga tudo.

Teste, na tomada, sem mexer no cabo:
1. Parte 1: `gddv=1`, `mode=1`, `sleep 2`, `mode=4`.
2. Carga: `for i in $(seq 12); do yes > /dev/null & done`
3. `sudo sysctl -w kern.acernitro.hwpboost=1`
4. `sudo powermetrics --samplers cpu_power -i 10000 -n 18 | grep 'Intel energy'` (3 minutos).
5. `sysctl kern.acernitro.hwpboost kern.acernitro.hwpboost_count` no início e no fim: a diferença dividida pelo
   tempo mostra com que frequência o macOS reescreve.
6. Sleep curto, acordar, ler `hwpboost` (deve continuar 1) e medir de novo.
7. `sudo sysctl -w kern.acernitro.hwpboost=0` e `killall yes`.

Log do kext: `sudo dmesg | grep -i acernitro` (é o caminho mais confiável) ou
`log show --last 10m --predicate 'process == "kernel" AND eventMessage CONTAINS[c] "acernitro"'`.

---

# Etapa 13: automação (EFI-pendrive-autoperf-2026-12-22)

Na tomada, sem comando nenhum:
- **Boot**, 20 s depois do kext iniciar: `GDDV` (só se `idpf` ≠ 0x55), `mode=1`, 2 s, `mode=4`, liga o `hwpboost`.
- **Wake**, 3 s depois: o mesmo (o `GDDV` normalmente pula, porque o `idpf` continua 0x55) e o timer do `hwpboost` volta.
- Na bateria não roda (registra "on battery, skipped").
- Tudo num timer do kext, fora da thread de sleep/wake.
- `kern.acernitro.autoperf` (1 padrão, 0 desliga); `-acernitroautooff` desliga só a automação. Com 0, nada roda
  sozinho e o `hwpboost` fica como estava. Os `sysctl` manuais continuam.
- Cada sequência termina com uma linha no `dmesg`: `autoperf boot|wake: pl1_mmio=... idpf=... hwpboost=...`, e avisa
  se o `pl1_mmio` não chegou a 55 W.

Teste:
1. Ligue na tomada. Espere 30 s depois do login. `sudo dmesg | grep -i 'autoperf'` → `pl1_mmio=55 W idpf=85 hwpboost=1`.
2. Carga `yes` x12 e `sudo powermetrics --samplers cpu_power -i 10000 -n 6 | grep 'Intel energy'` → ~35 W, sem comando.
3. Sleep curto, acorde, espere 10 s. `sudo dmesg | grep -i 'autoperf'` → linha `wake` com 55 W. Meça de novo com carga.
4. Bateria: tire o cabo, faça sleep e wake → `on battery, skipped`.
5. `sudo sysctl -w kern.acernitro.autoperf=0`, sleep e wake → nenhuma linha nova de `autoperf`.
Emergência: `-acernitroautooff` não pode ser posto pelo menu do OpenCore; grave `EFI-pendrive-hwptimer-2026-12-22`
(sem automação) ou `EFI-pendrive-sem-acer-2026-12-21` pelo Linux.

---

# Etapa 14: registro e PL1 (EFI-pendrive-autolog-2026-12-22)

- `sysctl -n kern.acernitro.log`: últimas 24 mensagens do kext, com segundos desde o boot. Substitui o `dmesg`.
- A linha de autoperf agora traz `pl1_msr` e `pl1_mmio` e só avisa se o `pl1_msr` não chegar a 55 W.
- Novos, só leitura: `pl1_msr_raw`, `pl1_mmio_raw` (0x59A0/0x59A4 inteiros), `pl1_msr_tau_ms`, `pl1_mmio_tau_ms`.

Teste, na tomada:
1. 30 s depois do login: `sysctl -n kern.acernitro.log` → linha `autoperf boot`.
2. `sysctl kern.acernitro.pl1_msr kern.acernitro.pl1_mmio kern.acernitro.pl1_msr_raw kern.acernitro.pl1_mmio_raw kern.acernitro.pl1_msr_tau_ms kern.acernitro.pl1_mmio_tau_ms`
3. Carga por **3 minutos** (mais que qualquer tau): `for i in $(seq 12); do yes > /dev/null & done`,
   `sudo powermetrics --samplers cpu_power -i 10000 -n 18 | grep 'Intel energy'`, `killall yes`.
   Se ficar em ~35 W os 3 minutos com `pl1_mmio=25`, o limite do MMIO não está valendo.
4. Sleep e wake, e `sysctl -n kern.acernitro.log` → linha `autoperf wake`.

---

# Etapa 15: boot na bateria e cabo sem sleep (EFI-pendrive-bateria2-2026-12-22; a bateria-2026-12-22 travava o boot)

- O `kern.acernitro.log` sobe antes de tudo, no probe/start, e fica mesmo se o start falhar.
- Primeiras linhas: `probe`, `start (Lilu 1)`, `first EC read: fan …/… ctmp … gtmp … ac …`, `started, ac=…`.
  Se a leitura do EC vier fora da faixa, aparece `(out of range, ignored)` e o kext segue.
- Chave SMC recusada, VirtualSMC sem handler ou registerPowerDriver falho: registra e segue.
- Cabo conectado (bit AC do EC 0 → 1, lido pelo timer de 1 s): `AC plugged in, autoperf in 3 s` e depois
  `autoperf ac: pl1_msr=… pl1_mmio=… idpf=… hwpboost=…`.

Teste:
1. Boot **na bateria**. `sysctl -n kern.acernitro.log` e `sysctl kern.acernitro.fan0_rpm kern.acernitro.cpu_temp kern.acernitro.ac`.
   Esperado: `started, ac=0` e, aos ~20 s, `autoperf boot: on battery, skipped`. Stats com ventoinhas e temperaturas.
2. Conecte o cabo, espere 10 s, leia o log: `AC plugged in` e `autoperf ac: … hwpboost=1`.
3. Carga `yes` x12 e `sudo powermetrics --samplers cpu_power -i 10000 -n 6 | grep 'Intel energy'` → ~35 W.
4. Se o passo 1 ainda der `unknown oid` em tudo, rode `sysctl -n kern.acernitro.log` mesmo assim e mande a saída.

---

# Etapa 16: escala dos P-cores (EFI-pendrive-pscale-2026-12-22)

- `kern.acernitro.pscale` (1 padrão, 0 desliga; `-acernitropscaleoff` desliga desde o boot). Com o `hwpboost`
  ligado, nos P-cores (CPUID.1A tipo 0x40) o `max` do 0x774 sobe para 58 (≈ 4,6 GHz), limitado ao highest do 0x771.
  Os E-cores não mudam. Mesmo timer e mesmo único `wrmsr` (0x774). `hwpboost=0` restaura os valores originais.

Teste, na tomada:
1. Depois do autoperf: `sysctl kern.acernitro.pscale kern.acernitro.hwpboost` → 1 e 1.
2. `sysctl -n kern.acernitro.cpu_msrs` → P-cores com `max` 58 no HWP_REQUEST; E-cores com `max` 34.
3. Um núcleo só: `yes > /dev/null &`, depois `sysctl -n kern.acernitro.cpu_msrs` e ver a frequência do núcleo
   ocupado (esperado > 3,6 GHz, até ~4,6). `killall yes`.
4. 12 núcleos: `for i in $(seq 12); do yes > /dev/null & done`, `sudo powermetrics --samplers cpu_power -i 10000 -n 6 | grep 'Intel energy'`
   e temperatura (`sysctl kern.acernitro.cpu_temp`). `killall yes`.
5. `sudo sysctl -w kern.acernitro.pscale=0`, esperar 10 s e repetir o passo 3 para comparar.

## Resultado da Etapa 16 (aprovada, kext 4e941b8d…)

- Boot na tomada: `started ac=1`, GDDV aos 20,5 s (idpf 0→85), `autoperf boot: pl1_msr=55 W pl1_mmio=55 W idpf=85
  hwpboost=1` aos 22,6 s. `pscale=1`, `hwpboost=1`.
- Um núcleo com carga: P-cores com max 58, desired 0, EPP 0; média de 3,9–4,2 GHz, núcleos ativos a 4,5 GHz.
- 12 núcleos (15 s): os 8 threads dos P-cores a 4,5 GHz, os 4 E-cores a 3,4 GHz; `pkg_mw` 48700, 43–45 W no
  powermetrics, `cpu_temp` 79, pacote ~76 °C.
- Parado, uma leitura pegou os valores do macOS (46/20/128) logo antes do timer corrigir: esperado.
- Antes da escala: ~35 W e P-cores a 3,6 GHz. A EFI pscale passa a ser a base estável.

# Etapa 17: start do kext e interface (EFI-pendrive-gui-2026-12-22 → gui2-2026-12-23)

Com a EFI gui (sysctls `fan_timeout` e `pkg_mw` para o AcerNitroMenu) o kext carregou e o start falhou:
`start (Lilu 0)` / `start failed: Lilu plugin not started`. Nada do caminho de start tinha mudado desde a pscale.

Causa: a rotina de carga do SDK do Lilu chama `requestAccess()` com `IOLockTryLock`. Se outro plugin (SMCProcessor,
que carrega no mesmo instante) segura a trava, volta LockError e o kext fica sem `startSuccess` o boot inteiro. É a
mesma falha do boot na bateria da Etapa 15 (kext carregado, nenhuma instância, sem log porque o log ainda não existia).

Correção (gui2, kext 7b0e2905…): rotina de carga própria (`kern_start.cpp`, `LILU_CUSTOM_KMOD_INIT`) que espera pela
trava; se o Lilu já tiver fechado os pedidos (TooLate), aplica as mesmas regras (boot-args, Sequoia) e sobe assim mesmo.

Resultado: `lilu kmod start 560 ms, requestAccess 0, shouldLoad 0, startSuccess 1` em todos os boots.

# Etapa 18: automação, pkg_mw e watchdog (EFI-pendrive-gui3-2026-12-28 → gui4-2026-12-28)

Defeitos da gui2 (primeiro boot pelo SSD):
- Falso wake: com o kext subindo a 0,5 s, a chamada inicial do macOS a `setPowerState(ligado)`, logo depois do
  `registerPowerDriver`, era tratada como wake. O "wake" (3 s) usava o mesmo timer e substituía o "boot" (20 s), e aos
  5,6 s o XCPM ainda não tinha ligado o HWP (`IA32_PM_ENABLE` bit 0 = 0), então o boost não pegava nenhum núcleo.
- `pkg_mw` = 0: o `sysctl` lê duas vezes seguidas (tamanho e valor); a janela entre as duas era de microssegundos.

gui3 (kext 69a02389…): wake só depois de um `setPowerState(0)`; eventos somados numa sequência só (`boot+wake`,
`boot+ac`); boost com nova tentativa a cada 2 s por até 60 s; `pkg_mw` numa janela fixa de 50 ms no MSR 0x611.
Resultado: 3 boots na tomada com `autoperf boot … hwpboost=1 pscale=1` (aos 22,6 s), 2 sleeps com `autoperf wake`,
boot na bateria com `on battery, skipped` e depois `autoperf ac … hwpboost=1`. `pkg_mw` 12–22 W parado, ~68 W num pico
logo depois de um wake (dentro do tau de 56 s o PL2 de 115 W permite isso).

gui4 (kext 18bda87c…), depois dos testes do AcerNitroMenu no Mac:
- O watchdog do `fan_timeout` passa a valer também para o Máximo (`fan=1`); o app manda keep-alive no Máximo e na
  proteção a 95 °C. Antes, um app travado em Máximo deixava as ventoinhas a 7284 RPM.
- Todo retorno ao Auto vai para o log: `fan max|manual -> auto: watchdog|sleep|stop|shutdown (fan_timeout N s)`.
- Limite de bateria: `battlimit` já é lido do firmware (WMBE 20). Com a bateria em 100 % o `pmset` diz "charged" com ou
  sem limite; a prova é com a bateria entre 81 e 99 %: `battery_state` = 0 e "not charging" em Até 80 %.
