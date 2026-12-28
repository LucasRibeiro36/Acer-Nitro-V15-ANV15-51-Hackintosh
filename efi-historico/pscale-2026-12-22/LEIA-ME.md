# EFI pscale-2026-12-22

Cópia de referência de `EFI-pendrive-pscale-2026-12-22`. Só entram o `config.plist` (PlatformInfo zerado: gere o seu),
as SSDTs e o SMCAcerNitro. Os outros arquivos são de terceiros: o `tools/build.sh` baixa as mesmas versões
(`tools/sources.tsv`). AMFIPass e NullMothSafe.efi vêm do app 1401 (`--nullmoth`) e não entram.

- OpenCore.efi: `11ba0b763d765fb82187214d1fa2ee5a9330f851461c12e34d532b7b91097875`

| Arquivo | Versão | sha256 |
|---|---|---|
| Kexts/AMFIAnchor.kext | 0.1.2 | `79eeb7568209e653a5703fb523381f16c483ce1408f13e964b0cb0ad6464cc43` |
| Kexts/AMFIAnchorInjector.kext | 1.0.0 | `sem binário` |
| Kexts/AMFIPass.kext | 1.4.1 | `4c35bc196d35c69b5f9dca83fe733801211c7828716f51585c7f5450039ca884` |
| Kexts/AppleALC.kext | 1.9.8 | `690b96189491b9d6f64aa552da6684714d80ade4ad4ec9027251c3257a2d16e8` |
| Kexts/BlueToolFixup.kext | 2.7.2 | `f3244382a43866138ff449b14f1e54fb069ad3e4b14cbc753858650efdbbce52` |
| Kexts/BrightnessKeys.kext | ? | `74c5cbc2dbeba0aec76f53582c350d7d2b42dc93f23a81884f288805c7add662` |
| Kexts/CpuTopologyRebuild.kext | 2.0.2 | `0e36496ff627db53002ad04bd8e1e910909e083e587609fb9b472d5f2d7bde07` |
| Kexts/ECEnabler.kext | 1.0.6 | `af2a3a6790a37f5ba71fbeaebc4e4e0d4f44cbbd6966089f0a8f7a454175213a` |
| Kexts/Lilu.kext | 1.7.2 | `ff98508b40a1eb5fb477029db8886412520f8e39965279ea331c99e3d2e3b274` |
| Kexts/NVMeFix.kext | 1.1.3 | `3e2632eaf09c6cb87e88c5681371e194c53b6653ddbf8693f0bbb1ae42470ef8` |
| Kexts/RealtekRTL8111.kext | 3.0.0 | `a9a99d105518bf2e1905321e35c68d127bb0414bca9ec0d40ad50cc43b55ef16` |
| Kexts/RestrictEvents.kext | 1.1.6 | `16979236f272c0500913882e5347e38d5bad1841ea619fe5a0311e9f768aea4e` |
| Kexts/SMCAcerNitro.kext | 1.0.0 | `4e941b8d4aead538aeacf2cd5c71dc5bf8ad78cda2cb6e64981506bff2da8fe5` |
| Kexts/SMCBatteryManager.kext | 1.3.8 | `2f0b3525cd85e803b8247ff959f16e3f434d3b8126328e11086b9c0bfddf9216` |
| Kexts/SMCProcessor.kext | 1.3.8 | `87b0c5497af7a4397180e351073ba047ff2683be95768f1f231589683e4edebe` |
| Kexts/SimpleMtkBtFw.kext | 1.1.0 | `8cb389edefb0ee68ef99fe984ae945f8c9cfcc33239592c6283b7e4cdc9fe237` |
| Kexts/SimpleMtkBtPatcher.kext | 1.1.0 | `716caec563cea696d5c4817b8377c523dadfe43150fe934c44b678c2f0cac623` |
| Kexts/USBToolBox.kext | ? | `c5c8dc205a079ee3f90b7875fb5ff622e4f15d32f29cf519123dab2822c422b7` |
| Kexts/UTBMap.kext | 1.0 | `sem binário` |
| Kexts/VirtualSMC.kext | 1.3.8 | `b55cd581b0127fe1a0ac050a69129ba5012b4547f6a9d1abfa3ad41849a2a246` |
| Kexts/VoodooI2C.kext | 2.9.1 | `78213b539c31a158bd3fce3fea7bf0da8380c442a94f2b13ddd91d43717c9037` |
| Kexts/VoodooI2CHID.kext | 1.0 | `65975f7018ef10e2f058f46492f52fe49a5e5e2680dc7cf66af12b167f1d7f0a` |
| Kexts/VoodooPS2Controller.kext | 2.3.7 | `f78d6bf95fb403eccdebf3590015606d5ce4ea73bb78c3f1f20f03ce037b4e24` |
| Kexts/WhateverXe.kext | 0.9.0 | `3f5af800b8dab5b435e56da0bfdce9f4dcf39cc117ddb330107904f715948989` |
| Drivers/OpenHfsPlus.efi | | `ad071af5173d840ad9061a6c62b0f6171fd9f1fda7c44cd95705b432dfdfd1cb` |
| Drivers/OpenRuntime.efi | | `cf2df818f7510ca1be321f1ff6481fcbe246c92b16a905ffc5ff654158e05b66` |
| Drivers/ResetNvramEntry.efi | | `e89433174be279f16a71cd19da8699baf6bc6f8372b642d3b3ed7eac4222166a` |
| Tools/NullMothSafe.efi | | `54f03812a91bed6ec7ad755554c520316443c8e08f755d25420f289cb2e9d734` |
| Tools/OpenShell.efi | | `6ea28271b19d610e77fe9f7717479a4daff1d26ffdd33cfbc8995a3a9c3bca58` |
