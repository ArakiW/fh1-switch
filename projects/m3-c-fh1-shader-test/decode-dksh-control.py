#!/usr/bin/env python3
"""Decode the DKSH control section of the Bentley_paint vertex shader.

The DkshHeader is:
    u32 magic            'DKSH'
    u32 header_sz        0x18
    u32 control_sz
    u32 code_sz
    u32 programs_off
    u32 num_programs
Then the control section starts at file offset 0 (rewind+fread(control_sz)),
and the code section starts at file offset control_sz.

The original control section begins with the same 24 bytes as the header,
then a small descriptor table. We want to find:
  - the declared binding set (which binding numbers the shader expects)
  - whether there is an implicit "system constants" slot at binding 0
"""
import struct, sys

def load(p):
    d = open(p, 'rb').read()
    magic, hsz, csz, codesz, poff, nprog = struct.unpack_from('<6I', d, 0)
    return d, magic, hsz, csz, codesz, poff, nprog

def dump(p, label):
    d, magic, hsz, csz, codesz, poff, nprog = load(p)
    print('=== %s: %s ===' % (label, p))
    print('  magic=%#x header_sz=%d control_sz=%#x code_sz=%#x programs_off=%#x num_programs=%d'
          % (magic, hsz, csz, codesz, poff, nprog))
    print('  filesize=%d  (0x18 + control_sz + code_sz = %#x)' % (len(d), 0x18 + csz + codesz))
    print('  control section, first 0x60 bytes after the 24-byte header copy:')
    off = 0x18
    for row in range(6):
        a = off + row * 16
        b = d[a:a+16]
        print('    %04x: %s   |%s|' % (a, ' '.join('%02x' % x for x in b),
              ''.join(chr(x) if 32 <= x < 127 else '.' for x in b)))
    # look for plausible 32-bit counts/offsets right after the header
    print('  u32 words right after the 24-byte header copy:')
    words = struct.unpack_from('<12I', d, 0x18)
    print('    ' + ' '.join('%#x' % w for w in words))
    print()

a = sys.argv[1]
b = sys.argv[2]
dump(a, 'ORIGINAL (no in declaration)')
dump(b, 'PATCHED (inPosition at location 0)')
