/*
 * SSDT-ACERPERF: Acer Nitro ANV15-51 (BIOS Insyde V1.60). In macOS only, asks the firmware once at boot for
 * the "balanced-performance" thermal profile (NitroSense "Performance"), the same call Linuwu Sense makes for
 * platform_profile=balanced-performance: WMBH(0, 0x16, Buffer {0x0B, 0x04, 0, 0, 0, 0, 0, 0}).
 * Only on AC power, read from ACDF in the EC's shared-memory window (SystemMemory, readable before the EC driver).
 * Fans are not touched (no WMBH 0x0E / 0x10). No method of the laptop is replaced or renamed.
 */
DefinitionBlock ("", "SSDT", 2, "ANV15", "ACERPERF", 0x00001000)
{
    External (_SB_.PC00.WMID.WMBH, MethodObj)            // WMI method block "BH", GUID 7A4DDFE7-..., SSDT10
    External (_SB_.PC00.LPCB.EC0_.ACDF, FieldUnitObj)    // AC adapter present, ERAM 0xFE708500 window, DSDT

    Scope (\_SB)
    {
        Device (APRF)
        {
            Name (_HID, "ACPF0001")
            Name (DONE, Zero)

            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin"))
                {
                    Return (0x0B)
                }

                Return (Zero)
            }

            Method (_INI, 0, Serialized)
            {
                If ((_OSI ("Darwin") && !DONE))
                {
                    DONE = One
                    If ((CondRefOf (\_SB.PC00.WMID.WMBH) && CondRefOf (\_SB.PC00.LPCB.EC0.ACDF)))
                    {
                        If ((\_SB.PC00.LPCB.EC0.ACDF == One))
                        {
                            // Byte 0 = 0x0B: misc setting "platform profile". Byte 1 = 0x04: Performance.
                            \_SB.PC00.WMID.WMBH (Zero, 0x16, Buffer (0x08)
                                {
                                    0x0B, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
                                })
                        }
                    }
                }
            }
        }
    }
}
