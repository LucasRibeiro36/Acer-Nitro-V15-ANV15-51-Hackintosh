# latsof-wake: estado (2026-12-21, 19:15)

## Problema
O microfone (LatSOFAudio 1.1.29-acer-rpl.5) para de captar depois do sleep. O contorno manual, testado pelo usuário, é
`sudo sysctl -w kern.latsof_lab="auto=0"`, esperar 5 s e `sudo sysctl -w kern.latsof_lab="auto=1"`.
O `Status` do ioreg continua `OK` mesmo com o microfone parado, então **não serve para detectar a falha**.
Só uma gravação real (QuickTime) mostra.

## Solução instalada: serviço `local.latsof-wake`
- Programa próprio em C (`latsof-wake.c`, ~150 linhas, só APIs públicas: `IORegisterForSystemPower` e `sysctlbyname`).
- A cada wake: espera 10 s → `auto=0` → espera 5 s → `auto=1` → 10 s depois registra o `Status`.
  Se o Mac dormir no meio, a sequência é cancelada e o próximo wake repete tudo.
- Não mexe no Wi-Fi nem em nenhum outro kext ou ajuste.
- Escolha em vez do sleepwatcher (MacPorts): menos peças (um binário + um plist, sem `port install` nem script de
  shell), código legível rodando como root, cancelamento quando o Mac volta a dormir, e log feito pelo próprio programa.

| Item | Caminho | Dono / modo | SHA-256 |
| --- | --- | --- | --- |
| Programa | `/usr/local/libexec/latsof-wake` | root:wheel 755 | `db3dc66cedb7e1723fc6b6ee1c4e0d7b93cf21aa2df6075e37f3458feb0340c3` |
| LaunchDaemon | `/Library/LaunchDaemons/local.latsof-wake.plist` | root:wheel 644 | `b2b0815b0e9eb636d80b353dd464272fbeff99dcce155f267869d6883636d45c` |
| Código | `~/hackintosh/mic/wake/latsof-wake.c` | — | `da230a1ae51df5b31849f90eb6872f5023fc43ae053755aae556a0ade93ba083` |
| Log | `/var/log/latsof-wake.log` | root:wheel 644 | — |

Pasta criada: `/usr/local/libexec` (antes `/usr/local` estava vazio). Como remover: `REMOVER.md`.

Instalação (19:06–19:09), cada passo conferido: `mkdir -p /usr/local/libexec` → `install` do binário (hash OK) →
`install` do plist (hash OK, `plutil` OK) → `launchctl bootstrap system` → `state = running`, PID 1953, uid 0, log
`iniciado (uid 0); aguardando wake`.

## Teste 1 (sleep 19:10:13 → wake 19:12:33, sem DarkWake): `teste-wake-1.txt`
```
19:09:58 sleep
19:12:33 wake (motivo: XDCI CNVW); auto=0 em 10 s
19:12:43 antes do auto=0: Status=OK
19:12:43 auto=0 -> ok
19:12:48 auto=1 -> ok
19:12:58 10 s depois do auto=1: Status=OK
```
ioreg depois: FW-Ready OK, IPC ROUND-TRIP OK, Topology 8 OK / 0 FAIL. Wi-Fi `en1` continuou active.

## Pendências
1. **Confirmar com gravação no QuickTime** (Arquivo → Nova Gravação de Áudio, microfone interno) que o microfone capta
   depois do wake. Sem isso o serviço não está validado: o teste 1 só prova que a sequência rodou.
2. Testar um sleep longo com DarkWake no meio, para ver o cancelamento (`sequência cancelada …`) e a repetição no wake
   seguinte.
3. O `latsof_auto=0` continua nos boot-args (o microfone só liga com `auto=1`). O serviço não muda isso: ele só age
   depois de um wake.
