# Plano A: CPUFriend (preparado, não gravado)

EFI: `~/Documentos/EFI-pendrive-cpufriend-2026-12-22` = EFI `ec` + `CPUFriend.kext` 1.3.0 (acidanthera, sha256 do zip
37645d96…dcde conferido) em `Kernel → Add`, **desligado**. Sozinho ele não faz nada: precisa do
`CPUFriendDataProvider.kext`, que é gerado no Mac a partir do plist da Apple para a placa.

Gerar no Mac (não precisa de sudo):
1. `cp /System/Library/Extensions/IOPlatformPluginFamily.kext/Contents/PlugIns/X86PlatformPlugin.kext/Contents/Resources/Mac-E1008331FDC96864.plist ~/`
2. Editar o EPP dos `FrequencyVectors` para desempenho (0x00–0x20). O jeito usual é o CPUFriendFriend
   (corpnewt) ou o `FrequencyVectors.bt` no 010 Editor.
3. `bash ResourceConverter.sh --kext ~/Mac-E1008331FDC96864.plist` → `CPUFriendDataProvider.kext`.
4. Mandar o kext gerado para o Linux. Eu acrescento à EFI, ligo os dois, valido e peço o ok.

Limite conhecido: enquanto o XCPM mandar `desired` baixo no `HWP_REQUEST`, o EPP pesa pouco.
