# Janela de memória do EC (ERAM) conferida no Linux, 2026-12-21

`ERAM` = SystemMemory 0xFE708500, 256 bytes (`DSDT.dsl:28016`). Lido com `le-ec.py` (/dev/mem, só leitura) e
comparado com o hwmon do acer-wmi (Linuwu Sense) e o coretemp, no carregador.

| Offset | Campo DSDT | Formato | Confere com | Amostra |
|---|---|---|---|---|
| +0x40 bit 0 | `ACDF` | bit | carregador ligado | 1 |
| +0x58 | `CTMP` | byte, °C | hwmon `temp1_input` (CPU segundo o EC), ±2 °C do coretemp | 42–43 |
| +0x59 | `GTMP` | byte, °C | GPU (0 com a RTX parada) | 0 |
| +0x52 | `ETP2` | byte, °C | hwmon `temp3_input` | 44 |
| +0x5C–0x5D | `CPUF` | 16 bits **big-endian**, RPM | hwmon `fan1_input` exato | 2545–2619 |
| +0x6A–0x6B | `GPUF` | 16 bits **big-endian**, RPM | hwmon `fan2_input` exato | 2331–2409 |

A ordem de byte bate com o `GGSI` do ACPI, que troca os bytes das palavras CPUF/GPUF (`SSDT10.dsl:1940`).
