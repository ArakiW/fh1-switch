#!/usr/bin/env python3
import struct
import subprocess

p = r'E:\AI\FH1_SWITCH\out\fh1-merged\fh1-switch.elf'
nm = r'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\toolchain\llvm-20.1.8\bin\llvm-nm.exe'

out = subprocess.run([nm, '--defined-only', '-C', p], capture_output=True, text=True)
syms = {}
for line in out.stdout.splitlines():
    parts = line.split(maxsplit=2)
    if len(parts) >= 3:
        try:
            addr = int(parts[0], 16)
            syms[addr] = parts[2]
        except ValueError:
            pass

with open(p,'rb') as f:
    f.seek(0x4ce9000)
    data = f.read(0x240)

entries = []
for i in range(0, len(data), 8):
    addr = struct.unpack_from('<Q', data, i)[0]
    name = syms.get(addr, '<unknown>')
    entries.append((i//8, addr, name))

print('All 72 .init_array entries (in execution order):')
print('idx  addr              name')
for idx, addr, name in entries:
    print(f'{idx:>3}  0x{addr:016X}  {name}')