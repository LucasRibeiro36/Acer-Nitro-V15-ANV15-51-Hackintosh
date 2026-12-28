# Depois do reboot: teste do LatSOFAudio.kext

Acer 1025:171E · macOS 15.8.4 · kext `com.hackintosh.LatSOFAudio` 1.1.29-acer-rpl.5

O primeiro boot ainda tem `latsof_auto=0` (no `config.plist` do pendrive, regravado a cada boot). O kext carrega mas não toca no hardware até o passo 2. Siga na ordem, e se um passo falhar, pare e veja "Se algo der errado" no fim.

Lembrete do Linux (MIC-LINUX.md): 2 microfones no PDM0, 48 kHz. Lá a voz só apareceu com +20 dB. **Som baixo não é falha do kext.** Falha é silêncio total, ou um nível que não mexe quando você fala.

---

## 0. Antes de mexer: alto-falantes e Wi-Fi com o kext parado

Isso serve de referência para comparar depois.

```sh
afplay /System/Library/Sounds/Glass.aiff          # deve tocar nos alto-falantes
kmutil showloaded --list-only | grep -i AirportMtk # Wi-Fi carregado
ping -c 3 1.1.1.1                                  # rede funcionando
```

## 1. O kext carregou?

```sh
kmutil showloaded --list-only | grep -i latsof
ioreg -lw0 -r -c LatSOFAudioDevice | grep -E '"Status"|FW-Ready|IPC-Test|Topology'
```

- **Esperado:** uma linha com `com.hackintosh.LatSOFAudio (1.1.29)`. O `ioreg` mostra o objeto, sem firmware carregado ainda, porque está parado.
- **Se `kmutil showloaded` não mostrar nada:** rode `kmutil inspect -a x86_64 -A /Library/KernelCollections/AuxiliaryKernelExtensions.kc | grep -c /Library/Extensions/`, que deve dar 12. Rode também `log show --last boot --predicate 'eventMessage CONTAINS "LatSOF"' | head -50`.

## 2. Ligar o DSP pelo sysctl

```sh
sudo sysctl -w kern.latsof_lab="auto=1"
sleep 10
ioreg -lw0 -r -c LatSOFAudioDevice | grep -E '"Status"|FW-Ready|FW-Version|IPC-Test|Topology'
log show --last 2m --predicate 'eventMessage CONTAINS "LatSOF"' | tail -60
```

- **Esperado:** `Status = "OK"`, `FW-Ready` OK, `IPC-Test` com ROUND-TRIP OK, `Topology` com 8 OK e 0 FAIL.
- **Se aparecer `Status = "deferred: …"`:** o kext está esperando o AppleHDA liberar o stream. Espere mais 10 s e rode o `ioreg` de novo.
- **Se aparecer `Status = "FAILED: …"`:** anote a mensagem exata, pare o kext com `sudo sysctl -w kern.latsof_lab="auto=0"` e me mande a saída do `ioreg` e do `log show`.
- **Depois do sysctl:** confira se os alto-falantes ainda tocam com `afplay /System/Library/Sounds/Glass.aiff`. Esse é o ponto de risco do stream emprestado do AppleHDA.

O `auto=1` vale só até o próximo reboot, porque o boot-arg volta a deixar o kext parado.

## 3. Gravar um teste

1. Em **Ajustes > Som > Entrada**, escolha **"Internal Microphone (SOF DMIC)"**. Fale normalmente e veja se a barra de nível mexe.
2. Abra o **QuickTime Player**, vá em **Arquivo > Nova Gravação de Áudio**, clique na setinha ao lado do botão vermelho e escolha **Internal Microphone (SOF DMIC)**. Grave uns 10 s falando, pare e ouça.
   - Se o QuickTime pedir acesso ao microfone, permita, feche-o com **⌘Q** e abra de novo. Um app que gravou silêncio antes da permissão continua gravando silêncio até ser reaberto.
3. Para ver o estado durante a gravação, rode em outro Terminal:
   ```sh
   ioreg -lw0 -r -c LatSOFAudioDevice | grep -E '"Status"|Engine'
   ```

**O que conta como sucesso:** a voz aparece na gravação, mesmo baixa. Se sair só chiado constante sem resposta à voz, ou silêncio absoluto, me mande o resultado. A próxima hipótese é o PDM1 (`LatSOFAudioDevice.cpp:3703`), mas o Linux indica PDM0.

## 4. Ajustar o ganho

O kext tem um ganho de software de **0 a +40 dB**, que começa em **+30 dB**. O controle é o **Volume de entrada** em Ajustes > Som > Entrada, com o microfone SOF selecionado.

- Para ver o valor em dB, abra **Configuração de Áudio e MIDI** (em Utilitários) e vá em **Internal Microphone (SOF DMIC) > Entrada**.
- Grave com o controle em ~75% (+30 dB) e depois no máximo (+40 dB). Compare as duas gravações.
- Se mesmo no máximo a voz ficar baixa demais para uso, ainda não é falha. O ganho máximo e a escala estão em `LatSOFKernelAudio.cpp:92` (padrão) e `:192` (faixa 0..40). Dá para recompilar com mais ganho depois.
- Se no máximo houver distorção ou clipping, baixe até sumir.

## 5. Conferir alto-falantes e Wi-Fi com o DSP ligado

```sh
afplay /System/Library/Sounds/Glass.aiff
kmutil showloaded --list-only | grep -i AirportMtk
ping -c 3 1.1.1.1
```

Teste também tocando música (YouTube ou Música) **enquanto o QuickTime grava**: as duas coisas precisam funcionar juntas. Se o áudio de saída travar ou o sistema congelar, pare o kext com `sudo sysctl -w kern.latsof_lab="auto=0"`. Se o sistema congelar de vez, reinicie: o boot-arg mantém o kext parado.

## 6. Testar o sleep

Faça isso só depois dos passos 2 a 5 estarem certos.

```sh
pmset sleepnow
```

Espere ~1 min e acorde o Mac. **Espere 20 s**, porque o kext tenta recarregar o DSP até 12 vezes, a cada ~1,5 s. Depois rode:

```sh
ioreg -lw0 -r -c LatSOFAudioDevice | grep -E '"Status"|Wake-Retry|BAR-Remap|Engine-Resume|DSP-Recovery'
log show --last 3m --predicate 'eventMessage CONTAINS "LatSOF"' | tail -60
afplay /System/Library/Sounds/Glass.aiff
ping -c 3 1.1.1.1
```

- **Esperado:** `Status = "OK"`, `BAR-Remap` sem FAILED e `Wake-Retry` indicando que terminou.
- **Depois do wake:** grave de novo no QuickTime e confira se a voz aparece. Se o QuickTime gravar silêncio, feche com ⌘Q e reabra antes de concluir que falhou.
- **Fechando a tampa:** repita o teste fechando a tampa em vez de usar o `pmset`.

## 7. Só se tudo acima passou: ligar sozinho no boot

Edite o `config.plist` do pendrive OPENCORE e tire `latsof_auto=0` dos boot-args:

```sh
diskutil mount disk3s1
cp /Volumes/OPENCORE/EFI/OC/config.plist /Volumes/OPENCORE/EFI/OC/config.plist.antes-latsof-auto
# edite NVRAM > Add > 7C436110-… > boot-args e remova " latsof_auto=0"
plutil -lint /Volumes/OPENCORE/EFI/OC/config.plist
```

Reinicie e confira se `Status = "OK"` aparece sozinho em ~5 s, sem o `sysctl`. Depois repita os passos 3, 5 e 6.

---

## Se algo der errado

**Com o macOS funcionando**, os comandos abaixo param o kext na hora:
```sh
sudo sysctl -w kern.latsof_lab="auto=0"
```

Para remover o kext de vez, rode um por vez. A AuxKC antiga volta por `.tmp` + `mv`, nunca por `cp` por cima da AuxKC em uso:
```sh
sudo rm -rf /Library/Extensions/LatSOFAudio.kext
sudo cp ~/hackintosh/mic/AuxKC-antes-do-LatSOF.kc /Library/KernelCollections/AuxKC-nova.tmp
sudo chown root:wheel /Library/KernelCollections/AuxKC-nova.tmp && sudo chmod 644 /Library/KernelCollections/AuxKC-nova.tmp
shasum -a 256 ~/hackintosh/mic/AuxKC-antes-do-LatSOF.kc /Library/KernelCollections/AuxKC-nova.tmp   # iguais, cb907cc6…
sudo mv -f /Library/KernelCollections/AuxKC-nova.tmp /Library/KernelCollections/AuxiliaryKernelExtensions.kc
```
Depois, reinicie.

**Se o macOS não iniciar**, tente nesta ordem:
1. No `config.plist` do pendrive, troque `latsof_auto=0` por `-latsofoff`.
2. Segure Shift no OpenCore para entrar no modo de segurança e rode a remoção acima.
3. Entre no Recovery, abra Utilitários > Terminal e rode:
   ```sh
   D="/Volumes/MacOS - Data"
   rm -rf "$D/Library/Extensions/LatSOFAudio.kext"
   cp -p "$D/Users/lucasr/hackintosh/mic/AuxKC-antes-do-LatSOF.kc" "$D/Library/KernelCollections/AuxiliaryKernelExtensions.kc"
   ```
   Se o FileVault estiver ligado, desbloqueie o volume antes, no Utilitário de Disco.
