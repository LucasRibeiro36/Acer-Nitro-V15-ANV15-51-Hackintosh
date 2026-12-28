# latsof-wake: religar o microfone depois do wake

## O que é
Um programa pequeno (`latsof-wake`, código em `~/hackintosh/mic/wake/latsof-wake.c`) que roda como LaunchDaemon
(root) e escuta as notificações de energia do macOS. A cada wake: espera 10 s, roda `kern.latsof_lab="auto=0"`,
espera 5 s, roda `kern.latsof_lab="auto=1"` e, 10 s depois, registra o `Status` do microfone. Se o Mac voltar a dormir
no meio, a sequência é cancelada e o próximo wake repete tudo. Não mexe no Wi-Fi nem em mais nada.

| Arquivo instalado | Origem | SHA-256 |
| --- | --- | --- |
| `/usr/local/libexec/latsof-wake` (root:wheel 755) | `~/hackintosh/mic/wake/latsof-wake` | `db3dc66cedb7e1723fc6b6ee1c4e0d7b93cf21aa2df6075e37f3458feb0340c3` |
| `/Library/LaunchDaemons/local.latsof-wake.plist` (root:wheel 644) | `~/hackintosh/mic/wake/local.latsof-wake.plist` | `b2b0815b0e9eb636d80b353dd464272fbeff99dcce155f267869d6883636d45c` |
| `/var/log/latsof-wake.log` | criado pelo programa | — |

Também é criada a pasta `/usr/local/libexec` (antes não existia; `/usr/local` estava vazio).

## Ver se está rodando
```sh
launchctl print system/local.latsof-wake
```
Esperado: `state = running`. O log:
```sh
tail -n 30 /var/log/latsof-wake.log
```

## Pausar sem remover (até o próximo boot)
```sh
sudo launchctl bootout system/local.latsof-wake
```
Para voltar a rodar:
```sh
sudo launchctl bootstrap system /Library/LaunchDaemons/local.latsof-wake.plist
```

## Remover de vez (um comando por vez)
1. Parar o serviço:
```sh
sudo launchctl bootout system/local.latsof-wake
```
2. Apagar o plist:
```sh
sudo rm /Library/LaunchDaemons/local.latsof-wake.plist
```
3. Apagar o programa:
```sh
sudo rm /usr/local/libexec/latsof-wake
```
4. Apagar a pasta, só se estiver vazia (o `rmdir` recusa se tiver outra coisa dentro):
```sh
sudo rmdir /usr/local/libexec
```
5. Apagar o log (opcional):
```sh
sudo rm /var/log/latsof-wake.log
```
6. Conferir. Esperado: "Could not find service" e "No such file or directory" nos dois arquivos.
```sh
launchctl print system/local.latsof-wake
```
```sh
ls -la /Library/LaunchDaemons/local.latsof-wake.plist /usr/local/libexec/latsof-wake
```

Pelo Recovery (se algum dia precisar), basta apagar o plist e reiniciar:
```sh
rm "/Volumes/MacOS - Data/Library/LaunchDaemons/local.latsof-wake.plist"
```

## Teste (depois de instalar)
1. Conferir o serviço e o log: deve ter a linha `iniciado (uid 0); aguardando wake`.
2. Menu Apple → Repouso, esperar 2 minutos e acordar.
3. Esperar 30 segundos sem mexer em nada.
4. Gravar:
```sh
tail -n 30 /var/log/latsof-wake.log > ~/hackintosh/mic/wake/teste-wake-1.txt
```
```sh
ioreg -lw0 -r -c LatSOFAudioDevice | grep -E '"(Status|FW-Ready|IPC-Test|Topology)"' >> ~/hackintosh/mic/wake/teste-wake-1.txt
```
Esperado no log: `sleep`, `wake (motivo: …)`, `auto=0 -> ok`, `auto=1 -> ok` e `10 s depois do auto=1: Status=OK`.
Depois, gravar alguns segundos no QuickTime (Arquivo → Nova Gravação de Áudio) para confirmar que o microfone capta.
