#!/usr/bin/env python3
"""Cross-check: which view0 pages did the host actually PLACE, versus which
pages did the guest actually TOUCH (from Eden's unmapped-fault log)?

A page the guest touches but the host never placed is a genuine missing mapping.
A page the host placed but the guest never touched is dead reservation.

SELF-CHECK: asserts that a known-placed page (0x130000000, the very first
place line seen in the log) IS in the placed set, and that a deliberately
fabricated page 0xDEADBEEF000 is NOT.
"""
import re, sys, collections

PLACE = re.compile(r'MMAN place addr=(0x[0-9A-Fa-f]+) want=(0x[0-9A-Fa-f]+) got=(0x[0-9A-Fa-f]+) rc=(\d+)')
FAULT = re.compile(
    r'^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:\d+:operator\(\): '
    r'Unmapped (Read32|Read64|Write32|Write64) @ (0x[0-9A-Fa-f]+)')

def main(trace, eden):
    placed = {}
    with open(trace, 'r', encoding='utf-8', errors='replace') as f:
        for ln in f:
            m = PLACE.search(ln)
            if m:
                a, want, got, rc = int(m.group(1), 16), int(m.group(2), 16), int(m.group(3), 16), int(m.group(4))
                if rc != 0 or got != want:
                    print(f"  !! place FAILED {a:#x} want={want:#x} got={got:#x} rc={rc}")
                placed[a] = want
    print(f"place lines: {len(placed)}   total bytes: {sum(placed.values()):#x}")

    touched = collections.Counter()
    firstt = {}
    with open(eden, 'r', encoding='utf-8', errors='replace') as f:
        for ln in f:
            m = FAULT.match(ln.rstrip('\n'))
            if m:
                a = int(m.group(3), 16) & ~0xFFF
                touched[a] += 1
                firstt.setdefault(a, float(m.group(1)))

    # ---- SELF CHECK ----
    assert 0x130000000 in placed, "SELFCHECK FAIL: known-placed page missing"
    assert 0xDEADBEEF000 not in placed, "SELFCHECK FAIL: fabricated page accepted"
    print("selfcheck ok (known-placed present, fabricated absent)")

    # normalise placed into pages
    pset = set()
    for a, want in placed.items():
        pset.update(range(a, a + want, 0x1000))

    print(f"\ndistinct place pages: {len(pset)}")
    print(f"distinct faulted pages: {len(touched)}")

    lo, hi = 0x130000000, 0x140000000
    fv = {p for p in touched if lo <= p < hi}
    pv = {p for p in pset if lo <= p < hi}

    print(f"\nview0: placed={len(pv)}  faulted={len(fv)}  "
          f"placed&faulted={len(pv & fv)}  placed-only={len(pv - fv)}  faulted-only={len(fv - pv)}")

    only = sorted(fv - pv)
    if only:
        print(f"\n*** {len(only)} pages were TOUCHED but NEVER PLACED (真缺失映射) ***")
        print(f"    span {only[0]:#x} .. {only[-1]:#x}")
        runs = []
        s = only[0]; p = only[0]
        for x in only[1:]:
            if x == p + 0x1000:
                p = x
            else:
                runs.append((s, p)); s = p = x
        runs.append((s, p))
        print(f"    {len(runs)} contiguous runs:")
        for a, b in runs[:20]:
            n = (b - a) // 0x1000 + 1
            print(f"      {a:#x} .. {b:#x}   {n} pages = {n*4} KiB   "
                  f"first_fault_t={firstt.get(a, -1):.2f}")

    both = sorted(pv & fv)
    if both:
        print(f"\n!! {len(both)} pages were BOTH placed and then faulted on "
              f"(placement lost / wrong flags) !!")
        for p in both[:20]:
            print(f"      {p:#x}  faults={touched[p]}  first_t={firstt.get(p,-1):.2f}")

    # highest placed view0 page vs highest faulted
    if pv:
        print(f"\nhighest placed view0 page : {max(pv):#x}  (guest phys {(max(pv)-0x100000000):#x})")
    if fv:
        print(f"highest faulted view0 page: {max(fv):#x}  (guest phys {(max(fv)-0x100000000):#x})")
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1], sys.argv[2]))
