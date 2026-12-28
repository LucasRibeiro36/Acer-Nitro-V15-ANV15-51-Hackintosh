DefinitionBlock ("", "SSDT", 2, "ACER", "PL1XOSI", 1)
{
    Method (\XOSI, 1, NotSerialized)
    {
        If ((_OSI ("Darwin")) && (Arg0 == "Windows 2015"))
        {
            Return (Ones)
        }
        Return (_OSI (Arg0))
    }
}
