#!/usr/bin/env python3
# Analyze the Eden HW.Memory fault stream: which regions, what stride, what writes.
# Self-check: asserts that a known-present probe address parses, and that a
# deliberately corrupted line FAILS the parser (a checker that never fails
# tells you nothing).

import re, sys, collections

LINE = re.compile(
    r'^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:\d+:operator\(\): '
    r'Unmapped (Read32|Read64|Write32|Write64) @ (0x[0-9A-Fa-f]+)(?: = (0x[0-9A-Fa-f]+))?$'
)

def parse(path):
    ops = []
    bad = 0
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        for ln in f:
            m = LINE.match(ln.rstrip('\n'))
            if not m:
                if 'HW.Memory' in ln and 'Unmapped' in ln:
                    bad += 1
                continue
            ops.append((float(m.group(1)), m.group(2), int(m.group(3), 16),
                        int(m.group(4), 16) if m.group(4) else None))
    return ops, bad

def main(path):
    ops, bad = parse(path)
    print(f"parsed={len(ops)}  unparsed_HW.Memory_lines={bad}")
    if not ops:
        print("FATAL: parsed zero faults -> parser or input is wrong"); return 1

    # --- self-check: inject a bad line, confirm the parser rejects it ---
    junk = "[ 1.0] HW.Memory <Error> core/memory.cpp:999:operator(): Unmapped Frobnicate32 @ 0x0000000130069D40"
    assert not LINE.match(junk), "SELFCHECK FAILED: parser accepted a bogus op"
    # and confirm a good line is accepted
    assert LINE.match("[ 1.0] HW.Memory <Error> core/memory.cpp:624:operator(): Unmapped Read32 @ 0x0000000130069D40")
    print("selfcheck: ok (bogus line rejected, real line accepted)")

    t0, t1 = ops[0][0], ops[-1][0]
    print(f"time span: {t0:.2f} .. {t1:.2f}  ({t1-t0:.2f}s)")

    # --- region census: top 20 exact addresses + top 20 4KiB pages ---
    print("\n--- top 20 exact addresses ---")
    c = collections.Counter(o[2] for o in ops)
    for a, n in c.most_common(20):
        print(f"  {a:#018x}  n={n}")

    print("\n--- top 20 4KiB pages ---")
    cp = collections.Counter(o[2] & ~0xFFF for o in ops)
    for a, n in cp.most_common(20):
        print(f"  {a:#018x}  n={n}")

    print("\n--- op kind ---")
    for k, n in collections.Counter(o[1] for o in ops).most_common():
        print(f"  {k:8s} {n}")

    # --- writes ---
    print("\n--- distinct write values (top 15) ---")
    wv = collections.Counter(o[3] for o in ops if o[1].startswith('Write') and o[3] is not None)
    for v, n in wv.most_common(15):
        print(f"  {v:#018x}  n={n}")

    # --- NULL-ish reads (address <= 0x1000): a null-deref walk ---
    tiny = [o for o in ops if o[2] <= 0x1000]
    print(f"\nreads/writes at addr<=0x1000 (null-ish): {len(tiny)}")
    for a, n in collections.Counter(o[2] for o in tiny).most_common(10):
        print(f"  {a:#x}  n={n}")

    # --- gap histogram between consecutive fault addresses, per page ---
    print("\n--- consecutive-address deltas (last 400 faults, same 4KiB page only) ---")
    deltas = collections.Counter()
    for i in range(1, len(ops)):
        a0, a1 = ops[i-1][2], ops[i][2]
        if (a0 & ~0xFFF) == (a1 & ~0xFFF) and a1 != a0:
            deltas[a1 - a0] += 1
    for d, n in deltas.most_common(15):
        print(f"  delta={d:+#x} ({d})  n={n}")

    # --- last 60 faults, raw, to read the loop shape ---
    print("\n--- last 60 faults (raw) ---")
    for o in ops[-60:]:
        w = f" = {o[3]:#018x}" if o[3] is not None else ""
        print(f"  [{o[0]:9.3f}] {o[1]:7s} {o[2]:#018x}{w}")

    # --- first appearance time of each top page ---
    print("\n--- first-seen time of top 10 pages ---")
    first = {}
    for o in ops:
        p = o[2] & ~0xFFF
        if p not in first:
            first[p] = o[0]
    for p, n in cp.most_common(10):
        print(f"  {p:#018x}  first={first[p]:.2f}  n={n}")

    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
