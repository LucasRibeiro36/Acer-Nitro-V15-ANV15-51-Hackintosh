/*
 * SSDT-ACERPERF v2: Acer Nitro ANV15-51 (BIOS Insyde V1.60). In macOS only, asks the firmware for the
 * "balanced-performance" thermal profile (NitroSense "Performance"), the call Linuwu Sense makes for
 * platform_profile=balanced-performance: WMBH(0, 0x16, Buffer {0x0B, 0x04, 0, 0, 0, 0, 0, 0}).
 * Only on AC power (ACDF, EC shared-memory window, readable before the EC driver).
 * When: once at boot (_INI), and again on wake if macOS calls \_SI._SST(1) after \_SI._SST(3).
 * The firmware has no \_SI, so nothing of the laptop is replaced or renamed.
 * Fans are not touched (no WMBH 0x0E / 0x10). Nothing is written to the EC.
 * Status for debugging: _UID of \_SB.APRF (bit0 _INI ran, bit1 Darwin, bit2 AC, bit3 WMBH called,
 * bits 8-15 first byte returned by WMBH, bits 16-23 times reapplied on wake).
 */
DefinitionBlock ("", "SSDT", 2, "ANV15", "ACERPERF", 0x00002000)
{
    External (_SB_.PC00.WMID.WMBH, MethodObj)
    External (_SB_.PC00.LPCB.EC0_.ACDF, FieldUnitObj)

    Scope (\_SB)
    {
        Device (APRF)
        {
            Name (_HID, "ACPF0001")
            Name (STAT, Zero)
            Name (WAKN, Zero)

            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin"))
                {
                    Return (0x0B)
                }

                Return (Zero)
            }

            Method (_UID, 0, NotSerialized)
            {
                Return ((STAT | (WAKN << 0x10)))
            }

            // Requests Performance if on AC. Returns the status bits of this call.
            Method (APLY, 0, Serialized)
            {
                Local0 = 0x02
                If ((CondRefOf (\_SB.PC00.WMID.WMBH) && CondRefOf (\_SB.PC00.LPCB.EC0.ACDF)))
                {
                    If ((\_SB.PC00.LPCB.EC0.ACDF == One))
                    {
                        Local0 |= 0x04
                        // Byte 0 = 0x0B: misc setting "platform profile". Byte 1 = 0x04: Performance.
                        Local1 = \_SB.PC00.WMID.WMBH (Zero, 0x16, Buffer (0x08)
                            {
                                0x0B, 0x04, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
                            })
                        Local0 |= 0x08
                        If ((ObjectType (Local1) == 0x03))
                        {
                            Local0 |= (DerefOf (Local1 [Zero]) << 0x08)
                        }
                    }
                }

                Return (Local0)
            }

            Method (_INI, 0, Serialized)
            {
                If ((_OSI ("Darwin") && (STAT == Zero)))
                {
                    STAT = (APLY () | One)
                }
            }
        }
    }

    // System indicator. macOS may call it with 3 when going to sleep and 1 when working again.
    Scope (\_SI)
    {
        Name (SLPT, Zero)
        Method (_SST, 1, Serialized)
        {
            If (_OSI ("Darwin"))
            {
                If ((Arg0 == 0x03))
                {
                    SLPT = One
                }
                ElseIf (((Arg0 == One) && (SLPT == One)))
                {
                    SLPT = Zero
                    \_SB.APRF.APLY ()
                    \_SB.APRF.WAKN++
                }
            }
        }
    }
}
