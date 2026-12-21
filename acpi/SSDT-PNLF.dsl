/*
 * Backlight device for the internal panel on the WhateverXe route (installed stage only).
 * The Intel UHD (PCI 00:02.0) is \_SB.PC00.GFX0 on this machine; Linux shows no PNLF device in its namespace.
 * _UID 19 (0x13) selects WhateverXe's brightness profile (b00t0x/WhateverXe#211).
 * _STA reports the device only on macOS, so Windows and Linux never see it.
 */
DefinitionBlock ("", "SSDT", 2, "ANV15", "PNLF", 0x00000000)
{
    External (_SB_.PC00.GFX0, DeviceObj)

    Scope (_SB.PC00.GFX0)
    {
        Device (PNLF)
        {
            Name (_HID, EisaId ("APP0002"))
            Name (_CID, "backlight")
            Name (_UID, 0x13)

            Method (_STA, 0, NotSerialized)
            {
                If (_OSI ("Darwin"))
                {
                    Return (0x0B)
                }

                Return (Zero)
            }
        }
    }
}
