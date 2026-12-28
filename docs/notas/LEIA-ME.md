# Hackintosh Acer Nitro ANV15-51: estado em 2026-12-21, 19:15

macOS Sequoia 15.8.4 (24H326), OpenCore 1.0.8 DEBUG em **pendrive**. Pastas: `wifi/` e `mic/`.

## Wi-Fi (MediaTek MT7921 `14c3:7961`): resolvido
- **Instalado:** AirportMtkWlan **2.4.7** (Arxusion, pacote oficial `Sequoia-WiFi`, sem recompilar), em
  `/Library/Extensions`, dentro da AuxKC. Substituiu o 1.5.0 (build local nmx), que não voltava do sleep.
- **Teste:** 2 de 2 wakes com volta automática (um com DarkWake, outro de 27 min). Bluetooth normal, link Wi-Fi 6
  (802.11ax, 1201 Mbit/s), ~190–255 Mbit/s de download.
- **Causa da falha antiga** (provada pelo log): a 1.5.0 forçava a recarga do firmware no wake, mas a placa não perde
  energia aqui. O `enable` falhava com `GET_NIC_CAPAB response size error` e não tentava de novo.
- **EFI:** boot-args `-mtknobtsubsysreset -mtkbtportresetoff` (obrigatórios com a 2.4.7: sem eles, o driver reseta
  o Bluetooth Lite-On `04ca:3802`).
- **Backups e volta:** `wifi/DESFAZER.md` (base estável 2.4.7, volta à 1.5.0, Recovery, EFI de emergência com
  `-mtkwlanoff`). Hashes: `wifi/HASHES.txt`. Análise completa: `wifi/RESULTADO.md`.
- **AirDrop:** não ativado (o pacote só de Wi-Fi não tem AWDL; ver `wifi/RESULTADO.md`, seção 6).

## Microfone (LatSOFAudio 1.1.29): contorno automático instalado, falta validar
- Para depois do sleep; volta com `kern.latsof_lab` `auto=0` → 5 s → `auto=1`.
- Serviço `local.latsof-wake` (LaunchDaemon próprio) faz isso 10 s depois de cada wake e grava em
  `/var/log/latsof-wake.log`.
- Teste 1 OK no log. **Pendente:** confirmar com uma gravação no QuickTime depois de um wake.
- Detalhes: `mic/wake/ESTADO.md`. Remover: `mic/wake/REMOVER.md`. Histórico do microfone: `mic/RESULTADO.md`.

## No Linux (`~/Documentos`)
- `EFI-pendrive-antes-wifi-2026-12-21`: EFI original (só junto com a volta à 1.5.0).
- `EFI-pendrive-wifi-2026-12-21`: EFI atual (com os boot-args de BT).
- `EFI-pendrive-wifi-desligado-2026-12-21`: emergência (mais `-mtkwlanoff`).

## Observações em aberto
- A versão de BT reportada mudou de v9730 c9233 (1.5.0) para v9478 c9493 (2.4.7), sem causa identificada e sem
  efeito prático.
- `~/nmx-intel/docs/knowledge/wifi.md` ainda descreve a 1.5.0 (hash `69536f72`); está desatualizado.

## RTX 3050 (nullmoth 3.4.1, headless): diagnóstico em `rtx/RESULTADO.md` (2026-12-21)
- A RTX roda apps, mas só para processos na `nvmtl-allow.txt`, e o app precisa escolhê-la (o padrão é a Intel).
  `geekbench_avx2` foi adicionado: Geekbench GPU Metal na RTX = **45627** (2026-12-21). Nota da Intel ainda não medida.
- HDMI (é da RTX): não havia monitor no boot (`connected 0`), então nenhum framebuffer foi criado. O caso com o monitor
  ligado antes do boot nunca foi testado.
