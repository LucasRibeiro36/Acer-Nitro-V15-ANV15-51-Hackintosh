# NitroSense-macOS (Thatisjigen) x SMCAcerNitro

Fonte: github.com/Thatisjigen/NitroSense-macOS, fork de ptnzzn/NitroSense-macOS. `main` = AN515-57 original
(EC em 0xFE0B0800, escreve no EC). `acer/current` (47e82a1) = versão do Thatisjigen para o ANV15-52. Licença GPL-3.0.

Partes: SSDT-NITRO (`\_SB.NTRO`, só Darwin) + NitroEC.kext (user client, lista branca) + nitrod (daemon root,
config.json, reaplica no start e no wake) + NitroSense.app (SwiftUI, barra de menus) + nitroctl (CLI).

Branch acer/current, ANV15-52:
- EC 0xFE708500, só leitura no kext (CTMP 0x58, CPUF 0x5C, GPUF 0x6A BE, AC 0x40 b0, PL1 0x14, PL2 0x16).
- WMBH 0x0E (Auto 0x410009 / Max 0x820009), 0x0F, 0x10 (duty, mín. imposto), 0x15, 0x16 {0B, 0/1/4}, 0x17.
- WMBE 0x14/0x15 (limite 80 %), WMAA (USB, teclado 30 s).
- Modo de energia: SMOD na SSDT grava TUGM e IDPF=0x55 no EC e chama `\_SB.PC00.LPCB.EC0._Q30`, que no ANV15-52
  grava PL1/PL2 na CPU. Escreve no EC.
- Nada de HWP: não lê nem escreve 0x774. O nitrod repete o modo no wake (+3 s).
- Watchdog: o kext põe as ventoinhas em Auto se o nitrod morrer ou ficar 10 s sem heartbeat.
- App: ventoinhas, modo, bateria, USB, teclado, monitoramento (powermetrics, RTX via RM), GPU por app.

No ANV15-51: o DSDT não tem `_Q30` (nem TUGM, CCOL, HIDB); a lista de _Qxx é outra. O caminho de modo dele não
existe aqui. Os métodos WMI e os offsets de sensores são os mesmos que o SMCAcerNitro já usa.

# IntelHybridCores (Thatisjigen, fork de rodgod-rr), MIT, v0.1.0

Plugin do Lilu: agendamento por QoS (segundo plano nos E-cores, primeiro plano nos P-cores), `hw.perflevel0/1` e
rótulos P/E no Monitor de Atividade. Não mexe em HWP, EPP, PL1 nem no 0x774.
Só carrega no Tahoe (`KernelVersion::Tahoe..Tahoe`); deslocamentos do xnu-12377, testados só no 26.7.2 (25G332).
Exige CpuTopologyRebuild desligado ou `ctrsmt=off`. Porte para o Sequoia (xnu-11215) = refazer os deslocamentos
(pset+0x8a0/0x8a8, tabela do dualq, must_idle) a partir do kernel 24.x.
