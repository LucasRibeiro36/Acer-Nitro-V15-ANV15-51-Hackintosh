# Parte 4: teste do AirportMtkWlan 2.4.7 depois de reiniciar

Regra: **não ligar o microfone** (não rodar `sysctl kern.latsof_lab`; `latsof_auto=0` continua nos boot-args).
Cabo de rede pode ficar ligado: os testes de rede abaixo forçam a interface `en1` (Wi-Fi).
Rode um comando por vez e mande a saída.

## Referência (1.5.0, medida em 2026-12-21 ~17:20, antes da troca)
- Wi-Fi: rede `<removido>`, 802.11ac, canal 48 (5 GHz, 80 MHz), WPA2 Personal, Transmit Rate 867.
- Velocidade por `en1`: **202,0 Mbit/s down / 67,3 Mbit/s up** (por `en0`, cabo: 268,1 / 30,9).
- Bluetooth: State On, Chipset THIRD_PARTY_DONGLE, Firmware v9730 c9233, Transport USB.
- Sleep: **não volta sozinho**; volta com Wi-Fi off/on em poucos segundos.
- Mais detalhes da falha em `mtklog-1.5.0-pos-wake.txt` e na seção C.1 do `RESULTADO.md`.

## 1. Logo depois do boot

1.1 Versão carregada. Esperado: `com.flxxxxddd.AirportMtkWlan (2.4.7) 017DE19C-4C78-3BCD-8B57-20216EB7220A`.
```sh
kmutil showloaded --list-only | grep -i AirportMtk
```
1.2 Resets de BT desligados e contadores de sono. Esperado: **nenhuma** linha `MtkBtSubsysReset` nem
`MtkBtPortReset*` (elas só aparecem se o reset rodar); `MTKSysPMSuspends`/`Resumes` em 0.
```sh
ioreg -rc AirportItlwm -w0 -l | grep -E '"(MtkBt[A-Za-z]*|MTKSysPM[A-Za-z]*|MTKWakeResumeStatus|MTKSleepSuspendStatus)"'
```
1.3 Bluetooth. Esperado: State On, THIRD_PARTY_DONGLE, Firmware v9730 c9233.
```sh
system_profiler SPBluetoothDataType | grep -E 'State:|Chipset|Firmware Version|Transport'
```
Também teste um dispositivo Bluetooth de verdade (mouse, fone ou teclado).

1.4 Conexão. Esperado: `status: active` com IP, e a mesma rede, PHY e canal da referência.
```sh
ifconfig en1
```
```sh
system_profiler SPAirPortDataType | sed -n '/Current Network Information:/,/Other Local/p' | grep -E 'PHY Mode|Channel|Transmit Rate|Signal / Noise|Security'
```
1.5 Velocidade pelo Wi-Fi (download 25 MB e upload 10 MB pelo `en1`). Compare com 202 / 67 Mbit/s.
```sh
curl -s -A Mozilla/5.0 --interface en1 -o /dev/null -w 'down %{speed_download} B/s\n' 'https://speed.cloudflare.com/__down?bytes=25000000'
```
```sh
head -c 10000000 /dev/zero | curl -s -A Mozilla/5.0 --interface en1 -X POST --data-binary @- -o /dev/null -w 'up %{speed_upload} B/s\n' https://speed.cloudflare.com/__up
```
(B/s × 8 ÷ 1 000 000 = Mbit/s; eu faço a conta.)

## 2. Sleep de 2 minutos
Menu Apple → Repouso. Espere **2 minutos** pelo relógio, depois acorde (tecla ou trackpad). **Não toque no Wi-Fi.**
Espere uns 30 segundos depois de acordar e anote o horário.

## 3. Depois de acordar, sem mexer no Wi-Fi

3.1 Voltou sozinho? Esperado: `status: active` com IP e o ping respondendo pelo Wi-Fi.
```sh
ifconfig en1
```
```sh
ping -c 5 -b en1 1.1.1.1
```
3.2 Contadores do driver. Esperado no sucesso: `MTKSysPMSuspends` e `MTKSysPMResumes` ≥ 1,
`MTKSysPMFailures` = 0, `MTKWakeResumeStatus` = 0. `MTKSysPMFwReloads` = 0 indica que o firmware ficou residente,
como a 1.5.0 mostrou.
```sh
ioreg -rc AirportItlwm -w0 -l | grep -E '"(MTKSysPM[A-Za-z]*|MTKWakeResumeStatus|MTKSleepSuspendStatus|MtkBt[A-Za-z]*)"'
```
3.3 Log do driver (sempre, deu certo ou não; **antes** de qualquer off/on ou reboot):
```sh
bash ~/nmx-build/wifi5/out/mtklog.sh > ~/hackintosh/wifi/mtklog-2.4.7-pos-wake.txt
```
3.4 Bluetooth depois do wake:
```sh
system_profiler SPBluetoothDataType | grep -E 'State:|Chipset|Firmware Version|Transport'
```
3.5 Se o Wi-Fi **não** voltou: desligar e ligar, e cronometrar quanto tempo até `active`.
```sh
networksetup -setairportpower en1 off
```
```sh
networksetup -setairportpower en1 on
```
```sh
ifconfig en1
```
Depois do off/on, capture o log de novo:
```sh
bash ~/nmx-build/wifi5/out/mtklog.sh > ~/hackintosh/wifi/mtklog-2.4.7-pos-offon.txt
```
3.6 Velocidade de novo (os dois `curl` do 1.5), para ver se o wake degradou o link.

## 4. Critério de decisão
- **Manter a 2.4.7** se: voltou sozinha do sleep (ou, no mínimo, volta com off/on como a 1.5.0), BT normal antes e
  depois do wake, sem resets de BT no ioreg, velocidade parecida ou melhor que 202 / 67, sem panic nem travamento.
- **Voltar para a 1.5.0** (`DESFAZER.md`, parte A) se: o BT quebrar, o Wi-Fi não conectar no boot, a velocidade cair
  muito, ou o Wi-Fi depois do sleep ficar **pior** que na 1.5.0 (por exemplo, off/on não recupera).
- Se não voltar sozinha, mas o resto estiver igual ou melhor: comparo os dois mtklogs e os contadores e digo se vale
  manter. Não há ganho no sleep nesse caso, e a decisão fica entre velocidade, BT e estabilidade.
- Repetir o sleep mais 1–2 vezes antes da decisão final (a 1.5.0 também teve DarkWake no meio, o que mudou o caminho).
