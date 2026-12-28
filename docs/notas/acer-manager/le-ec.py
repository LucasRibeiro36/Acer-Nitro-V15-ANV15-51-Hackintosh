#!/usr/bin/env python3
# Reads the EC shared-memory window (ERAM, 0xFE708500, DSDT) and compares with the acer-wmi hwmon. Read only.
# Run: sudo python3 -I le-ec.py
import glob, mmap, os, struct, time
BASE, PAGE = 0xFE708000, 0x1000
OFF = 0x500
fd = os.open('/dev/mem', os.O_RDONLY | os.O_SYNC)
m = mmap.mmap(fd, PAGE, mmap.MAP_SHARED, mmap.PROT_READ, offset=BASE)
hw = glob.glob('/sys/devices/platform/acer-wmi/hwmon/hwmon*')[0]
rd = lambda n: int(open(f'{hw}/{n}').read())
ct = [h for h in glob.glob('/sys/class/hwmon/hwmon*') if open(h + '/name').read().strip() == 'coretemp'][0]
print('ACDF(+40 bit0) CTMP(+58) GTMP(+59) ETP2(+52) | CPUF +5C (le/be) | GPUF +6A (le/be) || hwmon fan1 fan2 temp1 temp3 | coretemp')
for _ in range(6):
    b = lambda o: m[OFF + o]
    w = lambda o: (struct.unpack('<H', m[OFF + o:OFF + o + 2])[0], struct.unpack('>H', m[OFF + o:OFF + o + 2])[0])
    print(f"{b(0x40) & 1} {b(0x58)} {b(0x59)} {b(0x52)} | {w(0x5C)} | {w(0x6A)} || "
          f"{rd('fan1_input')} {rd('fan2_input')} {rd('temp1_input')//1000} {rd('temp3_input')//1000} | "
          f"{int(open(ct + '/temp1_input').read())//1000}")
    time.sleep(2)
