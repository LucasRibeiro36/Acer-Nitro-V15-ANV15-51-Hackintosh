# Relatório do AcerNitroMenu no Mac (2026-12-28)

Situação: compilado, testado e corrigido (3 pontos do app), e instalado pelo usuário com `./install.sh`.
Instalação conferida e sem pendências.

## Ambiente
- macOS 15.8.4 (24H326), Acer Nitro V15 ANV15-51.
- Command Line Tools em `/Library/Developer/CommandLineTools`, sem Xcode. Swift 6.1.2 (swiftlang-6.1.2.1.2).
- Kext `local.acernitro.SMCAcerNitro` 1.0.0, UUID 598BD983-DCFE-342C-8866-34953B5E90D5.
- `started` no log. O `autoperf boot` foi pulado (ligou na bateria); `autoperf ac` com `hwpboost=1 pscale=1`.

## Compilação
- `./build.sh --test`: `curve OK`.
- `./build.sh`: `Pronto: …/AcerNitroMenu.app`, sem erros nem avisos.
- A primeira compilação não precisou de mudanças. As correções abaixo vieram dos testes; o original está em
  `AcerNitroMenu.swift.orig`. Recompilado sem erros nem avisos, `curve OK`.

## Testes
Os cliques foram feitos por Acessibilidade no app real. Cada valor foi lido com `sysctl -n`.

| # | Ação | Esperado | Aconteceu | sysctl antes → depois | Resultado |
|---|---|---|---|---|---|
| 1 | Painel na tomada | Texto de estado e leituras iguais ao sysctl | "Desempenho máximo ativo: PL1 55 W, núcleos P até 4,6 GHz". Painel e sysctl, lidos em sequência: CPU 50/47 °C, GPU 44/43 °C, 3286/3281 e 2807/2807 RPM, 12,1/10,4 W, PL1 55/55 W | só leitura | Passou |
| 2 | Abrir o app | `fan_timeout` 15 | 15 | `fan_timeout` 120 → 15 | Passou |
| 3 | Máximo | ~7000 RPM em ~10 s | 7284/7187 RPM em 10 s, mantido aos 20 s; "Máximo nas duas ventoinhas" | `fan` 0 → 1 | Passou |
| 4 | Fixo 50%/50% | ~4000 RPM | 4053/4146 RPM, mantido aos 20 s; "Fixo: CPU 50%, GPU 50%" | `fan` 1 → 2; `fan_cpu` e `fan_gpu` 0 → 50 | Passou |
| 5 | `kill -9` em Fixo | Auto em ~15 s e "watchdog" no log | Auto na leitura de 12 s; RPM caiu para 2750/2513 aos 20 s. **Nenhuma linha "watchdog"** | `fan` 2 → 0 | Parcial |
| 6 | Curva, 12 `yes` por 60 s | % segue a temperatura | 30% a 46 °C; 55% a 71 °C; 65–70% a 75 °C; 30% a 50 °C 15 s após a carga. Pacote a ~43–45 W | `fan_cpu` 30 → 70 → 30 | Passou |
| 7 | Automático e Sair | `fan` 0, `fan_timeout` 120 | Igual ao esperado | `fan` 2 → 0; `fan_timeout` 15 → 120 | Passou |
| 8 | Até 80%, depois 100% | sysctl acompanha; `pmset` "not charging" | sysctl e textos certos. O `pmset`, ~5 s depois, seguiu em "100%; charged" | `battlimit` 0 → 1 → 0 | Parcial |
| 9 | Luz do teclado e USB | sysctl acompanha, sem aviso | Igual ao esperado | `kbtimeout` 1 → 0 → 1; `usbcharge` 30 → 20 → 30 | Passou |
| 10 | Núcleos P 3,6 e 4,6 GHz | Texto muda | "Desempenho ativo: … 3,6 GHz" e volta a "Desempenho máximo ativo: … 4,6 GHz" | `pscale` 1 → 0 → 1 | Passou |
| 11 | Tirar e recolocar o cabo | "Na bateria, automação pausada" e volta em ~5 s | Igual ao esperado; já em "máximo ativo" 2 s após o cabo | `ac` 1 → 0 → 1; `hwpboost` ficou em 1 | Passou |
| 12 | Registro → Copiar | Igual ao log | Mesmo texto (só difere a quebra de linha final do comando `sysctl`) | só leitura | Passou |
| 13 | Repouso e acordar | App responde; `autoperf wake … hwpboost=1` | Igual ao esperado, mesmo processo | `hwpboost` 1 → 1 | Passou |
| 14 | `hwpboost=0` na tomada | Aviso e botão | "Desempenho máximo inativo — boost desligado: o macOS limita os núcleos (cerca de 25 W)" e "Ligar o boost agora" | `hwpboost` 1 → 0 | Passou |
| 15 | Clicar no botão | Boost volta, botão some | Igual ao esperado | `hwpboost` 0 → 1 | Passou |

Rótulos de estado: todos descritivos, nenhum liga/desliga.
Proteção de 95/85 °C: constantes conferidas só no código, sem teste com calor.

## Correções no app (autorizadas pelo usuário)
| Mudança | Teste depois |
|---|---|
| `shutdown()` grava `fan=0` em qualquer modo | Sair em Máximo, Fixo e Curva: `fan` 1, 2 e 2 → 0; `fan_timeout` 15 → 120 |
| `tick()` repete `fan=1` a cada 2 s enquanto a proteção estiver ativa e o kext não confirmar | Cópia temporária com temperatura (96 e depois 80 °C) e 3 falhas de gravação simuladas: `fan=1` na 4ª tentativa, 7284 RPM, volta a 0 ao "esfriar" |
| `fixedSize` na nota do Painel | Nota inteira em `16-painel-corrigido.png` |

Os testes 1 a 15 foram feitos antes das correções; depois delas repeti só os afetados.

## Instalação (conferida às 10:54 e, após o ajuste, às 10:56)
- `/Applications/AcerNitroMenu.app`: executável idêntico ao compilado, com as 3 correções.
- `/etc/sudoers.d/acernitro`: root:wheel, 0440, 12273 bytes, mesmo tamanho da regra revisada (conteúdo não relido: exige sudo).
- Início no login ativado: `~/Library/LaunchAgents/local.acernitro.menu.plist` válido. Ainda não testado com um login real.
- App aberto a partir de `/Applications` e gravando sem senha: `fan_timeout=15`.
- **Defeito (resolvido):** `Info.plist` instalado como root com permissão 0700, ilegível para o usuário. O arquivo veio 0700 do pendrive e
  o `build.sh` usava `cp`, que mantém a permissão. Efeito: app sem identificador (`CFBundleIdentifier` nulo), tratado como
  `Foreground` (com ícone no Dock, `LSUIElement` ignorado), e a verificação da assinatura falha.
- **Correção na origem:** `build.sh` usa `install -m 644` (original em `build.sh.orig`). Recompilado: assinatura ok.
- **Correção no app instalado (feita pelo usuário):** `sudo chmod 644 /Applications/AcerNitroMenu.app/Contents/Info.plist`.
  Depois de reabrir: assinatura ok, app idêntico ao compilado, `CFBundleIdentifier` = `local.acernitro.menu`,
  tipo `UIElement` (só na barra de menus). Painel em `17-instalado.png`.

## Problemas encontrados
Os itens 1, 4 e 5 já estão corrigidos no app. Os itens 2 e 3 são do kext e seguem abertos.

1. **Sair em Máximo deixa as ventoinhas no máximo.** 18 s depois de Sair: `fan=1`, `fan_timeout=120`, 7284 RPM.
   `shutdown()` só grava `fan=0` em Fixo, Curva ou proteção. O painel e o README prometem a volta ao automático.
2. **O watchdog aparentemente não vale para `fan=1`.** O app não renova o comando em Máximo, e mesmo assim o modo durou
   mais de 15 s. Se o app travar em Máximo, é provável que fique assim (não testei `kill -9` em Máximo).
3. **Falta a linha "watchdog" no log** quando o kext volta sozinho ao automático (teste 5).
4. **Nota cortada no Painel:** "…no próximo boot…". Falta `.fixedSize(horizontal: false, vertical: true)`.
5. **Proteção a 95 °C sem nova tentativa** (só pela leitura do código): `failsafe` vira `true` antes de gravar `fan=1`;
   se a gravação falhar, o app não repete.

Observação: com o boost em 0, o PL1 continuou em 55 W. Os "cerca de 25 W" do texto não foram medidos aqui.

## Valores no fim dos testes
Com o app aberto, `fan_timeout` fica em 15; é o normal.
Iguais aos originais: `fan=0 fan_timeout=120 mode=4 battlimit=0 usbcharge=30 kbtimeout=1 autoperf=1 hwpboost=1 pscale=1`.
Exceção: `fan_cpu` e `fan_gpu` ficaram em 30 (eram 0). Com `fan=0`, a ventoinha segue no automático.
Para zerar: `sudo sysctl -w kern.acernitro.fan_cpu=0 kern.acernitro.fan_gpu=0` e depois conferir se `fan` segue em 0.

## Capturas (`capturas/`)
01-painel, 03-maximo, 04-fixo, 06-curva-repouso, 06-curva-carga, 08-energia, 08-limite80, 10-pscale0, 11-bateria,
11-cabo-2s, 11-cabo-7s, 12-registro, 13-apos-wake, 14-boost-desligado, 15-boost-religado, 16-painel-corrigido, 17-instalado (.png).

## Texto para o Claude Code do Linux
    AcerNitroMenu testado no Mac (macOS 15.8.4, Swift 6.1.2, só Command Line Tools). Compilou de primeira; curve OK.
    Testes 1 a 15: 13 passaram, 5 e 8 parciais. App instalado em /Applications, com início no login.
    Corrigi no app, com o original em AcerNitroMenu.swift.orig (traga o AcerNitroMenu.swift do Mac para o Linux):
    1. shutdown() grava fan=0 em qualquer modo (antes, Sair em Máximo deixava fan=1 e 7284 RPM). Testado nos 3 modos.
    2. tick() repete fan=1 a cada 2 s durante a proteção até o kext confirmar. Testado com temperatura e falha simuladas.
    3. fixedSize na nota "Com a automação ligada, o perfil volta…", que aparecia cortada no Painel.
    4. build.sh: "cp Info.plist" virou "install -m 644" (original em build.sh.orig; traga também). O arquivo vinha 0700 do
       pendrive e, instalado como root, ficava ilegível: app sem identificador, com ícone no Dock e assinatura inválida.
       No Mac já está resolvido (chmod 644 no instalado).
    Conferir no kext:
    5. O watchdog vale para fan=1? Em Máximo o app não manda keep-alive e o modo passou de 15 s com fan_timeout=15.
       Se não vale, um travamento do app em Máximo deixa as ventoinhas no máximo.
    6. No kill -9 em Fixo, fan voltou a 0 em até 12 s, mas o log não tem linha "watchdog", que o roteiro espera.
    Teste 8: battlimit 0 → 1 → 0 certo, mas o pmset seguiu em "100%; charged" após ~5 s; repetir com espera maior.
    Boost em 0: PL1 continuou em 55 W; os "cerca de 25 W" do texto não foram medidos no Mac.
    Boot na tomada não foi testado nesta sessão (ligou na bateria); ac e wake deram hwpboost=1 pscale=1.
