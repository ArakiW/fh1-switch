#!/usr/bin/env python3
"""Resolve guest code addresses to recompiled function names using the
address->function table in pinyon_shift_init.cpp.

SELF-CHECK: 0x82465EC0 must resolve to sub_82465EC0, and a bogus address
below the image base must resolve to NOTHING. A resolver that never fails
tells you nothing.
"""
import re, sys, bisect, io, os

INIT = r'E:\AI\FH1_SHIFT\INIT'
INIT = r'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default\pinyon_shift_init.cpp'

ENTRY = re.compile(r'\{\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_]\w*)\s*\}')

def load():
    ents = []
    with io.open(INIT, 'r', encoding='utf-8', errors='replace') as f:
        for m in ENTRY.finditer(f.read()):
            ents.append((int(m.group(1), 16), m.group(2)))
    ents.sort()
    return ents

def main(argv):
    ents = load()
    addrs = [e[0] for e in ents]
    print(f"table entries: {len(ents)}  range {ents[0][0]:#x}..{ents[-1][0]:#x}")

    # ---- SELF CHECK ----
    i = bisect.bisect_right(addrs, 0x82465EC0) - 1
    assert i >= 0 and ents[i][0] == 0x82465EC0, "SELFCHECK FAIL: known fn not exact"
    assert ents[i][1] == 'sub_82465EC0', f"SELFCHECK FAIL: got {ents[i][1]}"
    # containment check: an address strictly inside a known function must
    # resolve to that same function
    i2 = bisect.bisect_right(addrs, 0x82465EF8) - 1
    assert ents[i2][1] == 'sub_82465EC0', f"SELFCHECK FAIL: interior {ents[i2][1]}"
    # bogus address below image base must resolve to nothing
    bad = 0x1000
    j = bisect.bisect_right(addrs, bad) - 1
    assert j < 0, "SELFCHECK FAIL: bogus addr resolved"
    print("selfcheck ok (exact / interior / bogus-below-base)")

    for a in argv:
        a = a if a.lower().startswith('0x') else '0x' + a
        v = int(a, 16)
        i = bisect.bisect_right(addrs, v) - 1
        if i < 0:
            print(f"  {v:#010x}  -> (below image base, no function)")
        else:
            fstart, name = ents[i]
            print(f"  {v:#010x}  -> {name}  (+{v-fstart:#x}, fn@{fstart:#x})")
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
