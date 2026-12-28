#!/usr/bin/env python3
# Read-only: EC mailbox EMBX (DSDT OperationRegion EMBX, 0xFE708A00). CAUM = thermal mode, IDPF = 0x55 when the
# DTT data vault (\_SB.IETM.GDDV) ran, which selects the high power-limit table. Nothing is written.
import mmap, os
BASE = 0xFE708A00
fd = os.open("/dev/mem", os.O_RDONLY | os.O_SYNC)
m = mmap.mmap(fd, 0x1000, mmap.MAP_SHARED, mmap.PROT_READ, offset=BASE & ~0xFFF)
o = BASE & 0xFFF
print(f"CAUM (EMBX+0xD1) = {m[o + 0xD1]:#04x}")
print(f"IDPF (EMBX+0xD2) = {m[o + 0xD2]:#04x}")
m.close(); os.close(fd)
