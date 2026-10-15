#!/usr/bin/env python3
# Precise extent + timing of the guest-view0 forward scan.
# Self-check first: assert a known needle parses and a corrupted one does not.

import re, sys, collections

LINE = re.compile(
    r'^\[\s*([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:\d+:operator\(\): '
    r'Unmapped (Read32|Read64|Write32|Write64) @ (0x[0-9A-Fa-f]+)(?: = (0x[0-9A-Fa-f]+))?$'
)

def main(path):
    ops = []
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        for ln in f:
            m = LINE.match(ln.rstrip('\n'))
            if m:
                ops.append((float(m.group(1)), m.group(2), int(m.group(3), 16),
                            int(m.group(4), 16) if m.group(4) else None))

    # --- self-check ---
    good = "[ 9.9] HW.Memory <Error> core/memory.cpp:624:operator(): Unmapped Read32 @ 0x0000000130069D40"
    bad  = "[ 9.9] HW.Memory <Error> core/memory.cpp:624:operator(): Unmapped Read99 @ 0x0000000130069D40"
    assert LINE.match(good), "SELFCHECK FAIL: real line rejected"
    assert not LINE.match(bad), "SELFCHECK FAIL: bogus line accepted"
    print("selfcheck ok")

    # view0-mapped guest range of interest
    lo, hi = 0x130000000, 0x140000000
    view0 = [o for o in ops if lo <= o[2] < hi]
    print(f"\ntotal faults={len(ops)}  view0(0x130000000-0x140000000)={len(view0)}")

    if not view0:
        print("no view0 faults"); return 1

    a0 = min(o[2] for o in view0)
    a1 = max(o[2] for o in view0)
    print(f"view0 span: {a0:#x} .. {a1:#x}   = {a1-a0} bytes = {(a1-a0)/0x1000:.2f} KiB")
    print(f"           physical {a0-0x100000000:#x} .. {a1-0x100000000:#x}")

    pages = collections.Counter(o[2] & ~0xFFF for o in view0)
    ps = sorted(pages)
    print(f"\npages touched: {len(ps)}")
    print(f"  first {ps[0]:#x} n={pages[ps[0]]}")
    print(f"  last  {ps[-1]:#x} n={pages[ps[-1]]}")

    # contiguity of the page list
    gaps = [(ps[i], ps[i+1]) for i in range(len(ps)-1) if ps[i+1] != ps[i] + 0x1000]
    print(f"  page-list gaps: {len(gaps)}  {[(hex(x),hex(y)) for x,y in gaps[:8]]}")

    # n=1024 exactly? how many pages have that
    n1024 = [p for p, n in pages.items() if n == 1024]
    print(f"  pages with EXACTLY n=1024: {len(n1024)}  "
          f"({min(n1024):#x}..{max(n1024):#x})" if n1024 else "  pages with n=1024: 0")

    # timing: first/last time of the dense scan
    dense = [o for o in view0 if pages[o[2] & ~0xFFF] == 1024]
    if dense:
        print(f"\ndense(n=1024/page) faults: {len(dense)}")
        print(f"  first t={min(o[0] for o in dense):.2f}  last t={max(o[0] for o in dense):.2f}")

    # overall view0 time span
    print(f"\nview0 first t={min(o[0] for o in view0):.2f}  last t={max(o[0] for o in view0):.2f}")

    # host addresses (>= 0x100000000 but outside view0 range) -> host pointer leak targets
    host = [o for o in ops if o[2] >= 0x200000000]
    if host:
        hp = collections.Counter(o[2] & ~0xFFF for o in host)
        print(f"\nHOST-pointer targets: {len(host)} faults over {len(hp)} pages")
        for p, n in hp.most_common(10):
            print(f"  {p:#x} n={n}")

    # null-ish
    null = [o for o in ops if o[2] <= 0x1000]
    if null:
        print(f"\nnull-ish(<=0x1000) faults: {len(null)}, "
              f"first t={min(o[0] for o in null):.2f} last t={max(o[0] for o in null):.2f}")
        print("  distinct: " + ", ".join(f"{a:#x}x{n}" for a, n in
              sorted(collections.Counter(o[2] for o in null).items())[:14]))

    # 32-bit view of the view0 range -- is it a 0x30xxxxxx physical structure?
    print(f"\nview0 addresses as physical (minus 0x100000000), distinct low bytes sampled:")
    sampled = sorted({o[2] - 0x100000000 for o in view0})
    print(f"  count={len(sampled)} min={sampled[0]:#x} max={sampled[-1]:#x}")
    return 0

if __name__ == '__main__':
    sys.exit(main(sys.argv[1]))
