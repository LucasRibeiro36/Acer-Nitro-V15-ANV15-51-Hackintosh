# Roteiro para o Claude Code do Mac: compilar e testar o AcerNitroMenu

Contexto: Acer Nitro ANV15-51, macOS Sequoia 15.8.4. O kext SMCAcerNitro já roda (sensores, ventoinhas, bateria,
modo de desempenho automático). Este app é a interface. Regras: não instale nada além do que este roteiro pede;
`sudo` só pelos scripts abaixo, e o usuário digita a senha; não mexa na EFI.

## 0. Pré-requisitos
1. Primeiro `sysctl -n kern.acernitro.log`. Ele existe mesmo quando o start do kext falha.
   - Deve ter a linha `lilu kmod start … startSuccess 1` (ou `Lilu handshake missed …, starting anyway`) e, depois, `started`.
   - Se tiver `start failed` ou `start skipped`, pare e mande o log inteiro: o resto dos sysctls não existe e dá "unknown oid".
   - Se nem o log existir, o kext não carregou: confira `kextstat | grep acernitro`.
   - Na tomada, uns 25 s depois do boot, deve ter uma linha `autoperf boot: … hwpboost=1 pscale=1`. Logo no
     começo aparece `power on (initial), not a wake`: é normal. Se aparecer `autoperf wake` sem ter dormido,
     ou `hwpboost=0`, anote e mande o log.
2. `sysctl kern.acernitro.fan_timeout kern.acernitro.pkg_mw` deve responder (kext da EFI-pendrive-gui4-2026-12-28).
   `pkg_mw` demora ~50 ms e deve vir acima de 0 (uns 2000 a 8000 parado).
   Com o log em `started` e ainda "unknown oid" aqui, o pendrive tem o kext antigo.
3. `xcode-select -p` deve mostrar um caminho. Se não, peça ao usuário `xcode-select --install`.

## 1. Compilar
    cd <pasta>/AcerNitroMenu
    ./build.sh --test     # esperado: "curve OK"
    ./build.sh            # esperado: "Pronto: …/AcerNitroMenu.app"
Se o swiftc der erro, corrija só o necessário em AcerNitroMenu.swift (mínimo macOS 13, x86_64) e anote o que mudou.
Avisos de API obsoleta (onChange) podem ficar.

## 2. Instalar
    ./install.sh          # o usuário digita a senha; responda N ao login por enquanto
    sudo -n /usr/sbin/sysctl -w kern.acernitro.kbtimeout=$(sysctl -n kern.acernitro.kbtimeout)   # deve passar sem senha
    sudo -n /usr/sbin/sysctl -w kern.debug.x=1; echo "rc=$?"   # deve FALHAR (fora da regra)
    open /Applications/AcerNitroMenu.app

## 3. Testes (anote o resultado de cada um)
| # | Ação | Esperado |
|---|---|---|
| 1 | Abrir o menu, aba Painel, na tomada | "Desempenho máximo ativo: PL1 55 W, núcleos P até 4,6 GHz"; potência em W; temperaturas e RPM iguais a `sysctl kern.acernitro` |
| 2 | `sysctl kern.acernitro.fan_timeout` com o app aberto | 15 |
| 3 | Ventoinhas → Máximo | ~7000 RPM em ~10 s; texto "Máximo nas duas ventoinhas" |
| 4 | Ventoinhas → Fixo, CPU 50%, GPU 50% | ~4000 RPM; `sysctl kern.acernitro.fan` = 2 |
| 5 | Com Fixo, `killall -9 AcerNitroMenu`, esperar 20 s | `kern.acernitro.fan` = 0 (watchdog de 15 s); o log tem `fan manual -> auto: watchdog (fan_timeout 15 s)`. Reabra o app |
| 5b | Com Máximo, esperar 30 s com o app aberto; depois `killall -9 AcerNitroMenu` e esperar 20 s | aberto: `fan` continua 1 (keep-alive a cada 5 s); depois do kill: `fan` = 0 e o log tem `fan max -> auto: watchdog`. Reabra o app |
| 6 | Ventoinhas → Curva, carga `for i in $(seq 12); do yes >/dev/null & done` por 60 s, `killall yes` | o % segue a temperatura (texto "Curva: N% a T °C"); volta a baixar depois |
| 7 | Ventoinhas → Automático, depois Sair | `fan` = 0, `fan_timeout` = 120 |
| 8 | Energia → Até 80% e depois Até 100% | `sysctl kern.acernitro.battlimit` acompanha (é lido do firmware, WMBE 20, a cada leitura). Com a bateria em 100% o `pmset` mostra "charged" nos dois casos: não serve de prova. Para provar, com a bateria entre 81 e 99% e na tomada: em Até 80%, `sysctl kern.acernitro.battery_state` = 0 (parada) e `pmset -g batt` "not charging" em até 1 min; em Até 100%, `battery_state` = 2 e "charging" |
| 9 | Energia → luz do teclado e USB: trocar e voltar ao valor original | `sysctl` acompanha; nenhum aviso laranja |
| 10 | Painel → Núcleos P "Até 3,6 GHz", depois "Até 4,6 GHz" | `kern.acernitro.pscale` 0 e 1; texto do estado muda |
| 11 | Tirar o cabo | "Na bateria, automação pausada"; recolocar: em ~5 s volta a "Desempenho máximo ativo" |
| 12 | Aba Registro → Copiar | o texto colado é igual a `sysctl -n kern.acernitro.log` |
| 13 | Sleep de 1 min e acordar com o app aberto | o app continua respondendo; estado correto; o log tem `autoperf wake: … hwpboost=1` |
| 14 | `sudo sysctl -w kern.acernitro.hwpboost=0` na tomada, esperar 5 s | Painel: "Desempenho máximo inativo — boost desligado: PL1 segue em 55 W, mas o macOS pede clock baixo…" e o botão "Ligar o boost agora" |
| 15 | Clicar em "Ligar o boost agora" | `kern.acernitro.hwpboost` = 1; o texto volta a "Desempenho máximo ativo"; o botão some |

Não teste a proteção a 95 °C forçando calor; basta conferir no código que `failsafeOn` = 95 e `failsafeOff` = 85.

## Mudanças de 2026-12-28 (gui4) e testes a refazer
- Do Mac, adotadas: Sair volta ao Auto em qualquer modo; a proteção a 95 °C repete `fan=1` até o kext confirmar;
  `fixedSize` na nota do Painel; `build.sh` instala o Info.plist com 644.
- Novo no kext (gui4): o watchdog do `fan_timeout` vale também para o Máximo (`fan=1`), e todo retorno ao Auto
  vai para o `kern.acernitro.log` (`fan max|manual -> auto: watchdog|sleep|shutdown|stop`).
- Novo no app: keep-alive a cada 5 s também no Máximo e durante a proteção (`fan=1` regravado).
- Texto do boost desligado corrigido (o PL1 não cai; quem baixa é o pedido do XCPM).
- Refazer: 3, 5, 5b, 7 (Sair em Máximo), 8 (com a bateria abaixo de 100%) e 14. O resto não mudou.

## 4. Relatório
Mande ao usuário: saída do `./build.sh --test` e do `./build.sh`, mudanças no código (diff), tabela com
resultado de cada teste e `sysctl -n kern.acernitro.log | tail -15`.
