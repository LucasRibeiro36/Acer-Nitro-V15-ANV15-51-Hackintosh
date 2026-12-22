# Porte do controle térmico do Acer Nitro ANV15-51 para macOS Sequoia 15.8.4

**Conclusão.** Há um caminho ACPI para ler os cinco sensores e solicitar perfil, ventilação, limite de carga e temporização do teclado neste i5-13420H. O primeiro marco verificável no macOS é obter RPM e temperatura pelo mesmo método que funciona no Linux. A capacidade de trocar perfil não garante controlar o PL1 de 25 W. RGB não está entre os recursos WMI habilitados para este modelo.

## Máquina e implementação de referência

As leituras de `/sys/class/dmi/id/{product_name,board_name,sys_vendor,bios_version}` deram, respectivamente, **Nitro ANV15-51, Sportage_RTH, Acer, V1.60**. O DAMX classifica o ANV15-51 como testado e totalmente suportado em `src/Div-Acer-Manager-Max/Compatibility.md:21`. Isso descreve o produto Linux com detecção de recursos.

Nas referências abaixo, **L** significa `src/Linuwu-Sense/src/linuwu_sense.c`, **D** significa `src/Div-Linuwu-Sense/src/linuwu_sense.c` e **S** significa `acpi/SSDT10.dsl`. O fonte em `/usr/src/linuwu-sense-1.0/src/linuwu_sense.c` tem o mesmo SHA-256 de L, diferente de D. Isso identifica a árvore DKMS disponível, sem atestar o binário carregado. O dispositivo de plataforma chama-se acer-wmi também neste fork do driver Acer WMI.

L:864 e D:703 cruzam fabricante Acer e produto Nitro ANV15-51 via DMI e selecionam `quirk_acer_nitro` (L:669, D:577). A placa não participa desse teste. O quirk habilita `nitro_sense`. O grupo observado contém fan_speed, battery_limiter, battery_calibration, backlight_timeout e usb_charging, sem four_zoned_kb. A detecção por GUID seleciona a interface WMI, enquanto o quirk determina quais funções do modelo publicar (D:5086, D:5092, D:4734, D:4773). **O ANV15-52 tem outro caminho** em L:694,874,2531,2680. Escreve um índice em 0xFE708000+0x607 e chama EC0._Q30. O ANV15-51 segue o ramo WMI em L:2767. Copiar o caminho do 52 para o 51 seria um erro.

## Da interface gráfica até o firmware

Na árvore `src/Div-Acer-Manager-Max`, a GUI C#/.NET 9 com Avalonia e XAML (`DivAcerManagerMax/DivAcerManagerMax.csproj:4,12`) usa `DivAcerManagerMax/DAMXClient.cs:18,85,169`. Envia JSON UTF-8 com command e params por socket Unix de fluxo em /var/run/DAMX.sock. O daemon Python detecta arquivos disponíveis, recebe os comandos e lê/escreve texto no sysfs. Ver `DAMM-Daemon/DAMX-Daemon.py:32,486,711,737,771,805,824,879,924,1332`. A ABI entre GUI e daemon não contém GUIDs. A exceção de hardware é o backend HID opcional para teclado ENEK5130, descrito abaixo.

### Chamadas usadas pelo driver

Cada linha identifica o método AML e, por esta chave, o GUID completo (L:115–117, S:119). **AA** = WMAA / 61EF69EA-865C-4BC3-A502-A0DEBA0CB531. **BH** = WMBH / 7A4DDFE7-5B5D-40B4-8595-4408E0CC7F56. **BE** = WMBE / 79772EC5-04B1-4BFD-843C-61E7F77B6CC9. WMID é o dispositivo pai. Arg0 é inteiro zero (instância), Arg1 é o ID inteiro, Arg2 é o buffer. Na tabela todos os bytes e IDs estão em hexadecimal. Zeros finais completam o tamanho indicado. LE64(x) significa os oito bytes de x, menos significativo primeiro. Definições e wrappers em L:78–105,1968,2005,2036.

| Função | Método / ID | Entrada e interpretação | Fonte |
|---|---|---|---|
| Ler sensores disponíveis, RPM, temperatura e alimentação | BH/05 | 8 bytes. Primeiro byte 00 consulta máscara, 01 lê sensor indicado no segundo byte, 02 consulta alimentação. IDs 01 CPU °C, 02 CPU RPM, 03 temperatura externa, 06 GPU RPM, 0A GPU °C. Resposta de leitura com status em byte 0 e valor LE em bytes 1–2. hwmon multiplica °C por 1000. | L:2081,2147,5282,5387. S:1940,4384 |
| Ventoinhas automática/máxima | BH/0E | Ambas auto = LE64(0x410009), ambas máximas = LE64(0x820009). | L:3833–3850. S:4508 |
| Ventoinha manual | BH/0E seguido de BH/10 | Ambas manuais = LE64(0xC30009). Só GPU manual = LE64(0x10001), depois LE64(0xC00008). Só CPU manual = LE64(0x400008), depois LE64(0x30001). Em seguida uma chamada 10 por ventoinha manual com bytes [01 CPU ou 04 GPU, percentual, 00 × 6]. | L:3830,3854–3901. S:4508–4531 |
| Ler perfis disponíveis / atual | BH/17 | 4 bytes [0A ou 0B,00,00,00]. Byte 1 da resposta contém máscara por índice de perfil ou código atual. | L:2205,2706,2802. S:4629 |
| Aplicar perfil | BH/16 | 8 bytes [0B, perfil,00 × 6]. quiet=00, balanced=01, balanced-performance=04, low-power=06. 05 é turbo no driver, ausente das escolhas locais. Em quiet/low-power, o driver solicita auto primeiro. Restrições na bateria para quiet e perfis altos. | L:2190,2743–2792. S:4555 |
| Limite de carga a 80% / calibração | BE/14 lê, BE/15 grava | Consulta [01,01,00,00], resposta de 8 bytes com status das funções. Escrita [01, função, habilitar,00 × 5], função 01 limite, 02 calibração, habilitar 00/01. São operações distintas. | L:143,3646,3683,3699,3754,3781. S:4094–4116 |
| Timeout do teclado | AA/02 lê, AA/01 grava | Consulta [01,84,08,00,00,00,00,00]. Escrita [02,84,08,00,00,T,00,00], T=1E (30 s) ou 00. O DKMS compara o retorno com constantes. D preserva no byte 4 o brilho obtido antes da escrita e interpreta o byte de timeout isoladamente. Zerar o brilho pode apagar o teclado. | L:4186,4215. D:3878–3913. S:4023 |
| RGB, efeito global de quatro zonas | BH/14 grava, BH/15 lê | 16 bytes [modo,velocidade,brilho,00,direção,R,G,B,03,01,00 × 6]. Consulta LE64(1), retorno de 16 bytes. | L:4460,4479. D:3999,4048. S:4544–4555 |
| RGB por zona | BH/06 grava, BH/07 lê | No caminho genérico ativa modo estático com brilho global e envia [máscara,R,G,B,00 × 4] por zona, máscara 01/02/04/08. Consulta LE64(máscara). | L:4753,4863. D:4239,4269. S:4465 |
| Turbo legado em modelos com a capacidade | BH/04 lê LED, BH/02 grava LED, BH/0E ventilação, BH/16 ajustes OC | LE64(1) para consultar/desligar LED, LE64(0x10001) para ligar. Para ventilação, máscara dos canais nos bits baixos e modos de 2 bits a partir do bit 16, conforme número de fans do quirk. Ajustes OC índices 05 e 07 com valor 00 normal ou 02 turbo. | L:2109,2133,2165,2478. S:4436–4459,4508,4555 |

D:3498,3534,3581,2329,3334,3390 implementa os mesmos comandos centrais. O atalho Turbo legado e RGB não compõem o grupo Nitro básico. O daemon também procura HID I²C 0CF2:5130 e envia por ioctl HIDIOCSFEATURE os 11 bytes [A4,21,efeito,brilho,velocidade,direção,R,G,B,máscara,00], sem GUID nem método ACPI (`DAMM-Daemon/DAMX-Daemon.py:40,573,621`). Não houve correspondência desse ID nos uevents hidraw consultados.

## Inventário ACPI

O diretório contém DSDT.aml. As linhas **DSDT** abaixo vêm de sua descompilação local com iasl 20260930 (`iasl -p /tmp/porte-anv-dsdt -d acpi/DSDT.aml`). S:74 define o PNP0C14 de UID APGe em **\_SB.PC00.WMID**. A DSDT contém mais dois PNP0C14, WFDE e WFTE. Cada registro _WDG tem 20 bytes, os 16 iniciais em formato GUID de endianidade mista, seguidos de dois bytes de objeto ou notificação, contagem de instâncias e flags. 02=método, 08=evento, 00=dados, 05=dados caros de consultar e do tipo string. Instância de chamada é baseada em zero.

| Tabela e linha do bloco | GUID | Objeto ou evento | Instâncias | Flags | Implementação no dump |
|---|---|---|---:|---:|---|
| S:119 | 676aa15e-6a47-4d9f-a2cc-1e6d18d14026 | BC | 1 | 08 | _WED S:5210 |
| S:119 | 2e6b3ce2-6a58-4af2-8767-4640ca8a38e3 | AE | 1 | 08 | _WED S:5210 |
| S:119 | 61ef69ea-865c-4bc3-a502-a0deba0cb531 | AA | 1 | 02 | WMAA S:4023 |
| S:119 | 1ea0bc57-521e-461b-a7a9-5d36f141a82a | AE | 1 | 02 | WMAE S:4067 |
| S:119 | 79772ec5-04b1-4bfd-843c-61e7f77b6cc9 | BE | 1 | 02 | WMBE S:4094 |
| S:119 | 79772ec6-04b1-4bfd-843c-61e7f77b6cc9 | BF | 1 | 02 | WMBF ausente |
| S:119 | f75f5666-b8b3-4a5d-a91c-7488f62e5637 | BK | 1 | 02 | WMBK S:4159 |
| S:119 | fe1dbbda-3014-4856-870c-5b3a744bf341 | BL | 1 | 02 | WMBL S:4286 |
| S:119 | 77b0c3a7-f71d-43cb-b749-91cbff5ddc43 | BG | 1 | 02 | WMBG S:4367 |
| S:119 | 7a4ddfe7-5b5d-40b4-8595-4408e0cc7f56 | BH | 1 | 02 | WMBH S:4384 |
| S:119 | 4bb53443-488a-430d-a25c-874660e23bdd | AC | 1 | 02 | WMAC S:4654 |
| S:119 | a9d77ef6-55e0-4706-b139-96ace13f2269 | BD | 1 | 08 | _WED S:5210 |
| S:119 | 9f98130e-3b48-40b3-9402-de8e160f30cc | AB | 1 | 02 | WMAB S:4045 |
| S:119 | 48e699db-c63c-4472-9468-4b4189905d24 | BP | 1 | 02 | WMBP S:4717 |
| S:119 | fdae8c0c-6fa2-49c3-87a0-97483be485f2 | BP | 0 | 05 | WQBP S:4799 |
| S:119 | 05901221-d566-11d1-b2f0-00a0c9062910 | AB | 1 | 00 | WQAB S:2090 |
| DSDT:35574 | 2bc49def-7b15-4f05-8bb7-ee37b9547c0b | DE | 1 | 02 | WMDE DSDT:35585 |
| DSDT:35574 | a6fea33e-dabf-46f5-bfc8-460d961bec9f | D0 | 1 | 08 | _WED DSDT:35611 |
| DSDT:35574 | 05901221-d566-11d1-b2f0-00a0c9062910 | CC | 1 | 00 | WQCC DSDT:35621 |
| DSDT:35775 | 1f13ab7f-6220-4210-8f8e-8bb5e71ee969 | TE | 1 | 02 | WMTE DSDT:35783 |
| DSDT:35775 | 05901221-d566-11d1-b2f0-00a0c9062910 | CC | 1 | 00 | WQCC DSDT:35795 |

### Onde termina a evidência do AML

* **Sensores.** S:4384 trata BH/05 diretamente. S:1940 implementa GGSI no escopo EC0 e troca os bytes das palavras CPUF/GPUF. DSDT:28010 define VERM como EmbeddedControl, mas os sensores estão em **ERAM**, uma janela SystemMemory de 256 bytes em 0xFE708500 (DSDT:28016). ETP2 fica em +52h, CTMP/GTMP em +58h/+59h, CPUF em +5Ch e GPUF em +6Ah (DSDT:28086–28129). GGSI anuncia 0x0227. A ordem padrão de temp1–3 é CPU, GPU e externa (L:5282). A amostra Linux deu fan1/fan2 de 2333/2053 RPM e temp1–3 de 46000/0/48000 miligraus. Zero em um canal merece confirmação antes de alimentar uma curva térmica.
* **Controles.** Todos os IDs funcionais da tabela têm ramo AML correspondente. AA, BE e os ramos de escrita BH selecionam CTID e passam por WSMI. S:78 define os campos da caixa de comunicação AGNS (incluindo MTID, WMIB e CTID). S:2071–2082 grava o ID, copia os dados e envia D0h à porta SystemIO selecionada por PSSP. O manipulador SMI do firmware está fora do AML. Logo, para fan manual, limite e teclado, o caminho está demonstrado até o SMI. Não há base para substituir a chamada por uma escrita em endereço de EC deduzido. DSDT:28073–28131 também contém campos de estado, entre eles CPUT/GPUT, FANT e ACTP. O setter BH não os identifica como registrador gravável de perfil.
* **Perfil e potência.** BH/16 índice 0B chama WSMI. Com DPTF ativo, atualiza ODV0 e notifica IETM com 88h. Com NPCS ativo, atualiza parâmetros de orçamento da GPU e notifica NPCF com C0h/C1h (S:4555–4628). SSDT1.dsl:480 lê ODV0. SSDT1.dsl:553 mapeia CPWR relativo a MCHBAR e SSDT1.dsl:606,700,713 monta pacotes PPCC de limites para política térmica. Publicar esses valores é distinto de programar o limite ativo. ERAM contém PL1H/PL1L em +14h/+15h (DSDT:28021), sem atribuição a esses campos no caminho identificado. O setter não mostra escrita direta no registrador de PL1 do MCHBAR. SMI, EC e política do SO podem intervir. As leituras Linux long_term foram 55 W MSR e 25 W MMIO, portanto o teto mais restritivo observado é 25 W. A captura em balanced não determina se outro perfil altera o limite nem quem o aplica.
* **Dependência do SO.** DSDT:29692–29732 consulta versões de Windows via _OSI na inicialização. Nos três métodos de controle e em GGSI não aparece guarda direta por _OSI. Os condicionais DPTF/NPCS e os consumidores das notificações continuam relevantes. A presença de um método no dump não confirma o mesmo efeito em Darwin, nem justifica forçar uma resposta Windows global.

## Roteiro Linux para ensaio posterior

Somente as leituras foram feitas. Para um ensaio posterior, usar um shell que **já tenha permissão** nos atributos, fonte AC conectada e máquina ociosa. Se der permissão negada, encerrar. A GUI ou serviço com perfil por fonte pode reaplicar configurações. Conferir após cada comando. Os arquivos abaixo aceitam texto.

```sh
p=/sys/firmware/acpi/platform_profile
f=/sys/devices/platform/acer-wmi/nitro_sense/fan_speed
h=/sys/devices/platform/acer-wmi/hwmon
observar() {
    cat "$p" "$f"
    for s in "$h"/*/fan*_input "$h"/*/temp*_input /sys/class/powercap/{intel-rapl:0,intel-rapl-mmio:0}/constraint_0_power_limit_uw; do
        printf '%s ' "$s"
        cat "$s"
    done
}
cat /sys/firmware/acpi/platform_profile_choices
observar
```

Em Bash, escolher **um comando por vez**, aguardar estabilização e executar `observar`. Reler PL1 nos dois domínios sob a mesma alimentação. Em caso de erro ou RPM/temperatura incoerente, interromper o ensaio e restaurar os dois controles.

| Escrita proposta | Efeito e risco a observar |
|---|---|
| `printf '%s\n' low-power > "$p"` | Reduz desempenho e solicita ventoinhas automáticas. |
| `printf '%s\n' quiet > "$p"` | Prioriza silêncio, pode reduzir margem térmica e ser recusado na bateria. |
| `printf '%s\n' balanced-performance > "$p"` | Pode elevar consumo, temperatura e ruído. Comparar PL1 com balanced. |
| `printf '%s\n' balanced > "$p"` | Restaura perfil original. Conferir ventilação separadamente. |
| `printf '%s\n' '100,100' > "$f"` | Máximo em ambos os canais. Teste breve, ruído e desgaste. |
| `printf '%s\n' '80,80' > "$f"` | Manual, perde adaptação automática. Testar brevemente em repouso. Uma falha entre chamadas pode deixar apenas um canal alterado. |
| `printf '%s\n' '0,0' > "$f"` | Devolve ambos ao controle automático. Confirmar RPM físico pelo hwmon. |

Para voltar à referência observada, mesmo após erro parcial:

```sh
printf '%s\n' balanced > "$p"
printf '%s\n' '0,0' > "$f"
observar
```

`fan_speed` informa o último par em cache no driver (L:3911–3922). A solicitação auto pode resultar em RPM diferentes dos iniciais conforme temperatura. Se a restauração falhar, encerrar a carga e desligar a máquina se a temperatura continuar subindo.

## Arquitetura e esforço no macOS

1. **Kext IOKit x86_64.** Localizar o IOACPIPlatformDevice do caminho e UID APGe no IORegistry real (OpenCore pode renomear dispositivos). Validar modelo, BIOS e _WDG. Começar por `evaluateObject("WMBH", …)` com OSNumber(0), OSNumber(5) e OSData de oito bytes [01,02,00,00,00,00,00,00] para RPM da CPU. Exigir OSData do tamanho esperado, status zero e decodificar LE; parametrizar a mesma leitura para os demais sensores. Essa operação não requer o subsistema WMI do Windows. Depois implementar WMAA/WMBE/WMBH apenas pelas operações nomeadas da tabela. Usar um bloqueio comum entre métodos porque compartilham WMIB. Validar retorno por operação e reler estado quando possível. Um IOUserClient com seletores tipados e limites rígidos pode atender o daemon via IOServiceOpen/IOConnectCallStructMethod. Restringir escritas ao daemon autorizado, sem expor AML, portas ou endereços arbitrários.
2. **Daemon e GUI.** Preservar o socket, os comandos JSON, validação, preferências, perfis AC/bateria e componentes Avalonia. Substituir o acesso sysfs/hwmon por binding de IOKit no Python ou por uma pequena biblioteca nativa. Migrar o serviço para launchd, fonte de alimentação para IOPowerSources e eventos de suspensão para IOKit. Adaptar caminhos, empacotamento .NET e permissões do socket. Publicar capacidades realmente detectadas para a GUI. Se identificado um teclado HID compatível, o transporte macOS seria IOHIDDeviceSetReport com feature report; merece validação separada do kext.
3. **Falhas e convivência.** Um pedido manual pode persistir após queda da GUI/daemon. Prever retorno a auto no fechamento do cliente, timeout e antes de dormir/descarregar. Impedir chamadas durante transição de energia, reler sensores/perfil no wake e só então reabilitar comandos. O firmware pode rejeitar a restauração, e um travamento do kernel impede qualquer garantia por software. Evitar mapear ERAM para escrita, disputar o EC com AppleACPIEC/ECEnabler ou instalar dois controladores de fan. Para monitoramento, **um plugin VirtualSMC somente de leitura** pode publicar RPM e temperaturas a partir dos campos EC validados, observando endianidade, região real e chaves já registradas. Um método ACPI auxiliar de leitura pode preservar a arbitragem do firmware. Validar separadamente disponibilidade do EC no wake e canal GPU inativo.
4. **Estimativa de engenharia**, para uma pessoa com experiência IOKit e acesso local ao Sequoia deste modelo. Prova de leitura com comparação ao Linux, 2–5 dias úteis. Kext com controles, autorização e recuperação, mais 1–2 semanas. Daemon/GUI, empacotamento e ensaios de suspensão, energia e falha, mais 1–2 semanas. RGB depende do hardware; controle próprio de PL1 não faz parte da estimativa. O principal risco é validar comportamento do firmware em Darwin, sobretudo com a política DPTF ausente.

## Licenças

Os três arquivos `src/{Div-Acer-Manager-Max,Div-Linuwu-Sense,Linuwu-Sense}/LICENSE:1` contêm GPL versão 3. Os dois fontes C de driver também declaram **GPL-2.0-or-later** na linha 1, permitindo escolher a versão 3 para esse código. Ao distribuir binários de kext ou daemon derivados sob GPLv3, preservar avisos e licença, indicar modificações e fornecer aos destinatários o fonte correspondente, incluindo scripts de compilação/instalação, por uma modalidade admitida nos §§4–6. Aplicam-se as condições sobre informações de instalação quando couber o §6. Modificar para uso privado não impõe publicação. Um daemon DAMX modificado continua derivado mesmo trocando sysfs por IOKit. Implementar um cliente independente de um protocolo documentado é situação diferente de copiar implementação. Um socket, por si só, não decide se dois componentes distribuídos constituem obra única. Antes de distribuir um kext derivado, examinar a compatibilidade da distribuição com os termos do SDK e dependências Apple; o dump e as licenças locais não resolvem essa questão.

**Limites da investigação.** Sem instalação, rede, sudo, teste de escrita ou execução em Darwin. A análise estática não revela o manipulador SMI nem demonstra alteração causal de PL1. A validação em hardware continua pendente para as operações de controle e a recuperação após sleep.
