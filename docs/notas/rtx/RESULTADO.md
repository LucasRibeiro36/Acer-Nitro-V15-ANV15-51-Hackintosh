# RTX 3050: diagnóstico (2026-12-21, 19:50)

Nada foi alterado no sistema. Só leitura, logs e um programa de teste compilado em `~/hackintosh/rtx/`.

**Resumo.** A RTX **funciona** para apps: o teste em Metal rodou nela com resultado correto. O Geekbench não a usa
porque quem roda os testes é o processo **`geekbench_avx2`**, não o "Geekbench 7". Só o "Geekbench 7" está na lista de
permissão. Os contadores `nvaccel_*` medem a ponte de vídeo do WindowServer, não o trabalho de apps, por isso ficam em 0.
A saída de vídeo não liga porque, neste boot, **não havia nenhum monitor no HDMI** (o HDMI é da RTX): o driver
enumerou o único conector, achou `connected 0` e não criou nenhum framebuffer.

## 1. Driver instalado e kexts carregados [medido]

| Item | Versão |
| --- | --- |
| App 1401 | 3.4.1 |
| NVRM, NVRMFB, NVAccel, NVRMAGDC (`com.nullmoth.*`, em /Library/Extensions) | 3.4.1, os quatro carregados |
| NMTrustList | 1.0.0 (no disco; não aparece em `kmutil showloaded`) |
| Plugin Metal `NVMTLDriver.bundle` | 0.1 (NVK/Vulkan 1.4.362) |
| WhateverXe | 0.9.0, mais AppleIntelTGLCompat 0.8.1, AppleIntelTGLGraphics(+Framebuffer) 16.0.0, Lilu 1.7.2 |

- `system_profiler` lista as duas GPUs. Intel UHD `0xa7a8`, Metal 2, dona do painel interno. RTX 3050 6GB Laptop
  `0x25ac`, PCIe x4, 6 GB, Metal 2, sem tela.
- Boot-args com `nvfb=1 nvaccel=1 nvfbheads=4` e também `-nmintelfboff -allow3d -disablegfxfirmware`.
- Lista de permissão `/Library/GPUBundles/nvmtl-allow.txt`: cabeçalho do `ondemand.sh` e uma linha só, `Geekbench 7`. A
  lista original do nullmoth (`*` e `!WindowServer`) está guardada em `nvmtl-allow.txt.nullmoth`.
- Notas do nmx-intel desatualizadas: `docs/status.md` (12-08) ainda fala em nullmoth 3.0 e WhateverXe 0.8.3.

## 2. Teste em Metal (`mtltest`) [medido]

O programa `~/hackintosh/rtx/mtltest.m` (binário SHA `f9fc35dd…`) faz três coisas:
- lista todos os `MTLDevice`;
- roda um kernel de cálculo em cada um (16 M floats, `y = x*2+1`, 20 despachos);
- confere todos os resultados.

A saída completa está em `mtltest-saida.txt`.

O plugin do nullmoth decide pelo **nome do processo** (`getprogname()`, comparação exata com cada linha da lista).
Por isso rodei o mesmo binário com três nomes:

| Nome do processo | Dispositivos vistos | Resultado |
| --- | --- | --- |
| `mtltest` (fora da lista) | só `Intel(R) TGL Unknown` | Intel OK |
| `Geekbench 7` (na lista) | Intel **e** `NVIDIA GeForce RTX 3050 6GB Laptop GPU (NVMTL over … NVK GA107-A)` | **RTX: 16 777 216 valores certos, status Completed** |
| `geekbench_avx2` (fora da lista) | só a Intel | log do plugin: `no rule in nvmtl-allow.txt matches geekbench_avx2: no device` |

Contadores antes e depois do teste na RTX:

| Contador | Antes | Depois |
| --- | --- | --- |
| `nvaccel_vm_alloc`, `nvaccel_res_new`, `nvaccel_iop` | 0 | **0** |
| `nvrm_isr_count` | 11 | 33 (e 55 numa segunda execução) |
| `nvrm_evt_posts` | 2 | 24 (e 46) |

O log do kernel mostra o processo do teste abrindo clientes no NVRM (`client 0 bound to pid 1227`).

- **A RTX aparece e o cálculo roda nela** [medido]. O trabalho de um app passa pelo NVK (Vulkan) direto ao NVRM, e o
  que se mexe são as interrupções do NVRM. Os `nvaccel_*` pertencem ao NVAccel, a ponte de superfícies e de vídeo do
  WindowServer, que no modo headless fica parada [inferido do teste e do código]. Para saber se um app usa a RTX, os
  sinais certos são `nvrm_isr_count` subindo e o processo na lista de `ondemand.sh status` (que procura
  `libvulkan_nouveau` aberto).
- **O dispositivo padrão continua sendo a Intel**, mesmo para um processo na lista: `MTLCreateSystemDefaultDevice` devolve
  a Intel [medido]. Um app só usa a RTX se listar os dispositivos e escolher (o Geekbench deixa escolher; jogos, Blender
  e o Chrome costumam escolher a GPU de alto desempenho).
- **Desempenho neste teste:** a RTX levou 11,9 ms por despacho contra 2,4 ms na Intel. O teste usa buffers
  compartilhados (memória do sistema, lida pela RTX através do PCIe x4), então mede o barramento, não a GPU. Não serve
  de benchmark.
- **Por que o Geekbench mostrou a Intel** [medido]: o app "Geekbench 7" é só a interface. Os testes rodam em
  `Contents/Resources/geekbench_avx2` (há também `geekbench7` e `geekbench_aarch64`). Esse processo não está na lista,
  então só vê a Intel, mesmo com a RTX escolhida na interface. Às 19:35:29 um processo (pid 967) abriu a RTX e saiu;
  provavelmente foi a própria interface listando as GPUs [inferido, o processo já não existe].

## 3. Por que o `nvfb=1` não liga a saída de vídeo

**O que o log deste boot mostra** [medido, `/usr/bin/log show --last boot`, processo kernel]:

```
19:32:48 NVRM-fb: device: heads 4 connectors 1 …
19:32:48 NVRM-fb: getDisplays: 1 handle(s); this GPU has 4 heads and 1 connectors
19:32:48 NVRM-fb: dpy 0/1 0x100: connected 0 edid 0 B connector 0x0 headMask 0x0 internal 0
19:32:48 NVRM-fb: ENUMERATED: 0 connected display(s) of 1 handle(s), 4 heads available
19:32:48 NVRM-fb: index 0: only 0 display(s) connected -- nothing to drive, not starting
19:32:48 NVRM-xnu: auto-go: no display on any NVIDIA connector - not waiting for heads
19:32:49 NVAccel: headless check: no display on any NVIDIA connector and another GPU shows the desktop after 6 s
         -- MetalPluginName restored WITHOUT arming: apps get the NVIDIA Metal device, WindowServer stays on the display's GPU
19:32:58 NVRM-xnu: auto-go: display stack: heads 0x0 accel 0 agdc -99 k5 -99 iop -99
```

No ioreg: 4 `NVRMDisplay` (vêm do `nvfbheads=4`), `connected-displays = 0`, nenhum `NVRMNVDAFramebuffer` e
`nvrm-display = "heads 0x0 …"`. Depois disso não aparece nenhum evento de conexão (hotplug) até agora.

**Explicação:**
1. O `nvfb=1` só libera o NVRMFB para iniciar, e ele iniciou. Mas o NVRMFB só cria uma tela quando o NVKMS diz que há um
   monitor no conector (`nvrm-fb.cpp`: sem display conectado, "nothing to drive, not starting").
2. A RTX tem **um único conector**, e as notas do nmx-intel provaram que é o **HDMI** (pitfall 2026-11-24: o EDID do
   projetor apareceu no `NVRMNVDAFramebuffer`, não no da Intel). Neste boot ele respondeu `connected 0`, `edid 0 B`.
3. Sem tela, o NVAccel decide "headless" em 6 s, dá a RTX aos apps e deixa o WindowServer na Intel. Daí
   `nvaccel_headless=1`, `nvaccelfb=0` e `heads_published=0`. É o comportamento previsto, não uma falha.

**Pergunta para você:** havia um monitor ligado no HDMI ao iniciar? Se não havia, está explicado. Se havia, o problema
está antes do macOS (cabo, monitor, porta), porque o NVKMS não recebeu EDID nenhum.

**O WhateverXe na tela interna impede o HDMI?**
- **Não bloqueia a detecção** [medido em 11-24 e no código]. O HDMI é da RTX, e o WhateverXe não toca nele: em 11-24,
  com o mesmo hybrid, o projetor foi detectado no framebuffer da NVIDIA.
- **Mas a tela só foi detectada depois do boot**, e aí não acendeu [medido em 11-24]: `heads_published 1`,
  `heads_registered 0`, `NVAccelHeadless = Yes`. A decisão "headless" é tomada uma vez, poucos segundos após o
  boot, e depois o WindowServer nunca recebe a RTX.
- **Nunca foi testado aqui:** monitor ligado **antes** de iniciar. Aí a tela da NVIDIA publica no boot, o NVAccel não
  entra em headless e o WindowServer teria **dois aceleradores ao mesmo tempo**: o TGL da Intel (painel) e o da NVIDIA
  (HDMI). As notas do nmx-intel (hybrid-route.md, "Risks") registram que essa combinação nunca foi vista em nenhuma
  máquina.
- **O modo `nmhybrid` não serve com o WhateverXe.** Esse modo do nullmoth faz a RTX compor tudo e entregar ao painel pelo
  `NMIntelFB`, mas o `NMIntelFB` está desligado (`-nmintelfboff`) porque o framebuffer da Apple (WhateverXe) é dono do
  painel. O doc do nullmoth diz que esse modo "não foi rodado em nenhum laptop híbrido" e que a aceleração da Intel não
  faz parte dele.
- Não consegui consultar as issues do nullmoth (o `gh` não está instalado). Usei o CHANGELOG e o
  `docs/HYBRID-LAPTOPS.md` da tag v3.4.1, que diz: "An external display on an HDMI or DisplayPort connector that belongs
  to the NVIDIA GPU works without this path". Isso vale para máquinas em que o WindowServer roda na NVIDIA; com o painel
  acelerado pelo WhateverXe é o caso não testado acima [inferido].

## 4. O que testar a seguir

### A. RTX para o Geekbench e outros apps (risco baixo, recomendado primeiro)
1. Pôr o processo que trabalha na lista: `sudo bash ~/nmx-intel/tools/hybrid/ondemand.sh add geekbench_avx2`. Muda só o
   arquivo `/Library/GPUBundles/nvmtl-allow.txt`.
2. Reabrir o Geekbench, escolher Compute → Metal → RTX 3050, rodar e conferir `nvrm_isr_count` antes e depois.
3. Desfazer: `sudo bash ~/nmx-intel/tools/hybrid/ondemand.sh remove geekbench_avx2`.

Riscos:
- Um teste do Geekbench pode usar algo que o NVK ainda não suporta e travar só o `geekbench_avx2`.
- Com o boost padrão, a RTX fica no clock máximo enquanto o processo existe (mais consumo e calor).
- O app 1401 pode reescrever a lista quando reinstala o driver; depois de uma atualização é preciso rodar o `add` de novo.

Para outros apps, a regra é a mesma: pôr na lista o nome do processo que desenha, que muitas vezes é um auxiliar
(Chrome: "Google Chrome Helper (GPU)"). Dá para conferir rodando o `mtltest` com o nome copiado. Apps que só usam o
dispositivo padrão continuam na Intel.

### B. HDMI na RTX
1. **Monitor ligado antes de iniciar, sem mudar nada** (risco médio). Ligar o monitor no HDMI com o Mac desligado,
   iniciar e rodar `sudo bash ~/nmx-intel/tools/hybrid/hdmi-check.sh`.
   - Se der certo: `heads_published` em 1 ou mais, `nvaccel_headless` 0, `IODisplayConnect` no framebuffer da NVIDIA e o
     monitor aparece em Ajustes → Telas.
   - Riscos: é a combinação de dois aceleradores, nunca vista. O WindowServer pode travar, ficar com a tela preta ou
     reiniciar em loop.
   - Saídas: tirar o cabo HDMI e reiniciar (volta ao headless); no OpenCore, Space → "Start once without NVIDIA driver";
     ou a EFI de emergência.
   - O efeito colateral provável, se acender: o WindowServer passaria a usar a RTX também, e ela não desligaria por
     inatividade (`nvrtd3`).
2. **Ligar o monitor com o Mac já ligado:** já se sabe que não acende (11-24). Não vale repetir.
3. **Rota `nmhybrid`, ou voltar à rota "só RTX" com `NMIntelFB`** (risco alto). Exige mudar a EFI, tirar o WhateverXe do
   painel e perder a aceleração da Intel. Não recomendo agora.

**Ordem sugerida:** A primeiro, que é reversível com um comando e prova o uso de apps; depois B.1, num momento em que um
reboot com tela preta não atrapalhe e com o pendrive de emergência à mão.

## 5. Teste A feito: Geekbench na RTX (19:52–19:56) [medido]
- `ondemand.sh add geekbench_avx2`: a lista passou a ter `Geekbench 7` e `geekbench_avx2`.
- A primeira tentativa pela interface não usou a RTX: o worker abriu a RTX, mas `nvrm_isr_count` só foi de 55 a 57.
  Motivo: a API padrão do Geekbench é OpenCL, que só tem `TGL Graphics`, e em Metal o dispositivo 0 é a Intel.
- `geekbench_avx2 --gpu-list`: Metal 0 = Intel(R) TGL Unknown, Metal 1 = RTX 3050 (NVMTL/NVK GA107-A); OpenCL 0 = TGL.
- `geekbench_avx2 --gpu Metal --gpu-device-id 1` (saída em `geekbench-rtx.txt`): Device Name = RTX 3050. Rodaram os
  10 testes sem erro (Background Blur, Face Tracking, Super Resolution, Horizon Detection, Photo Filter, Video Filter,
  RAW, Feature Matching, Path Tracer, Particle Physics). **GPU Score 45627**. Resultado publicado pelo Geekbench
  em https://browser.geekbench.com/v7/gpu/530668. `nvrm_isr_count` foi de 57 a 33017 e `nvrm_evt_posts` de 49 a 74735.
- Na interface: em Compute, escolher a API **Metal** e o dispositivo **NVIDIA GeForce RTX 3050**.

## Estado em 2026-12-21, 20:00
- **Apps na RTX: funciona.** É preciso ter na lista o nome do processo que trabalha e o app precisa escolher a RTX;
  o dispositivo padrão continua sendo a Intel. Lista atual (`/Library/GPUBundles/nvmtl-allow.txt`): `Geekbench 7`,
  `geekbench_avx2`. Para tirar: `sudo bash ~/nmx-intel/tools/hybrid/ondemand.sh remove geekbench_avx2`.
- **Geekbench GPU (Metal) na RTX: 45627.** A nota da Intel nas mesmas condições ainda não foi medida (mesmo comando com
  `--gpu-device-id 0`).
- **HDMI: pendente (teste B.1).** Ligar o monitor antes de iniciar. Risco médio.
