#!/usr/bin/env python3
# Read-only: prints the firmware variables (GNVS, DSDT.dsl:1173) that gate the GUAM/SPL1 path that cuts PL1.
# GUAM only runs when S0ID == 1 and OSYS < 0x07DF; SPL1/RPL1 only when PLCS != 0. Nothing is written.
import mmap, os, struct
BASE, SIZE = 0x358F9018, 0x0D1D
FIELDS = {"OSYS": (0x000, 2), "DPTF": (0x072, 1), "S0ID": (0x09D, 1),
          "PSCP": (0x214, 1), "PLCS": (0x2F4, 1), "PLVL": (0x2F5, 2)}
page = BASE & ~(mmap.PAGESIZE - 1)
fd = os.open("/dev/mem", os.O_RDONLY | os.O_SYNC)
m = mmap.mmap(fd, BASE - page + SIZE, mmap.MAP_SHARED, mmap.PROT_READ, offset=page)
for name, (off, width) in FIELDS.items():
    raw = m[BASE - page + off: BASE - page + off + width]
    v = struct.unpack("<H" if width == 2 else "<B", raw)[0]
    print(f"{name} = {v:#06x} ({v})")
m.close(); os.close(fd)
