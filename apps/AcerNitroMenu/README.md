# AcerNitroMenu

App de barra de menus para o macOS. Controla o kext SMCAcerNitro do Acer Nitro V15 ANV15-51.
Precisa do kext com `kern.acernitro.fan_timeout` e `kern.acernitro.pkg_mw` (EFI-pendrive-gui-2026-12-22 ou mais nova).

## Abas
- **Painel:** estado real do desempenho em texto ("Desempenho máximo ativo: PL1 55 W, núcleos P até 4,6 GHz",
  "Na bateria, automação pausada"), potência do pacote, PL1, temperaturas, ventoinhas. Ajustes: automação,
  escala dos núcleos P, correção do pedido do macOS (hwpboost) e perfil do firmware.
- **Ventoinhas:** Automático, Máximo, Fixo (30–100% por ventoinha) ou Curva (4 pontos temperatura → %, pela CPU).
- **Energia:** limite de 80%, carga USB com o notebook desligado, luz do teclado.
- **Registro:** `kern.acernitro.log`, com botão de copiar.

Sem calibração da bateria (removida do kext).

## Segurança das ventoinhas
- A 95 °C (CPU ou GPU), qualquer modo vai ao máximo até 85 °C.
- Ao abrir, o app baixa o watchdog do kext para 15 s e manda um comando a cada 5 s nos modos Fixo e Curva.
  Se o app travar ou for morto, o kext volta ao automático em 15 s. Ao sair, volta ao automático e o watchdog a 120 s.
- O kext também volta ao automático no sleep e no desligamento.
- Cada escrita lê o valor antes (não reescreve o mesmo) e confere depois; diferença vira aviso no app.

## Compilar, testar, instalar (no Mac, com Xcode ou Command Line Tools)
    ./build.sh --test     # teste da curva da ventoinha
    ./build.sh
    ./install.sh          # pergunta se inicia no login; --login não pergunta
    ./uninstall.sh

## Segurança do sudo
- O app escreve com `sudo -n /usr/sbin/sysctl -w kern.acernitro.<nome>=<valor>`.
- `/etc/sudoers.d/acernitro` vale só para o seu usuário e lista os valores exatos de cada nome (mode, fan, fan_cpu,
  fan_gpu, fan_timeout, battlimit, usbcharge, kbtimeout, autoperf, hwpboost, pscale). Sem `*`: no sudoers o `*`
  aceita espaços, e qualquer programa poderia acrescentar outros sysctls e gravá-los como root.
- O app valida nome e valor antes de executar.

Ideias de interface (curva, proteção a 95 °C, volta rápida ao automático, ler antes e conferir depois) vêm do
NitroSense-macOS (GPL-3.0) só como referência; nenhum código foi copiado.
