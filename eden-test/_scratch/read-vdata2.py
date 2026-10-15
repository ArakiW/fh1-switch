#!/usr/bin/env python3
"""Read the vdata2 run: did the three absent functions show up in the REST of .data?

Range 0 for this run is 0x82400000-0x86000000 (the 60 MB the previous slice
never looked at). A class vtable for those three would sit wherever the linker
put it; if it exists at all, this is where it has to be.

Positive control requirement: before reading an "absent", show that the scan
produced CODE-PTR rows in this range AND resolve at least one of them through
register.cpp to prove the instrument reads real function pointers here.
"""
import io
import os
import re
import sys
from collections import Counter

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"

WATCH = {
    "82A74820": "job-queue producer  (the ONLY KeSetEvent for 0x833165A0)",
    "82A748A0": "  its entry #2", "82A748AC": "  its entry #3",
    "82A748D4": "  its entry #4", "82A748E4": "  its entry #5",
    "82A746F8": "drainer thread entry (waits 0x833165A0)",
    "82A7A280": "other frozen thread",
    # Positive controls carried over from the FIRST slice, which we know are in
    # tables. If they are absent HERE too, this range simply has no tables and
    # tells us nothing -- which is itself worth knowing.
    "82A7D528": "CONTROL: known vtable member (found in slice 1)",
    "82A7DD60": "CONTROL: known vtable member (found in slice 1)",
    "82A7E930": "CONTROL: known vtable member (found in slice 1)",
}


def newest(prefix):
    c = sorted(d for d in os.listdir(RUNS) if d.startswith(prefix))
    return os.path.join(RUNS, c[-1]) if c else None


def main():
    run = newest("vdata2")
    if not run:
        print("no vdata2 run")
        return 2
    log = os.path.join(run, "fh1_hostptr_scan.log")
    print("run: %s" % os.path.basename(run))
    if not os.path.exists(log):
        print("no hostptr log yet")
        return 2

    lines = io.open(log, encoding="utf-8", errors="replace").read().replace("\x00", "").splitlines()
    passes = len(re.findall(r"HOSTPTR-SCAN seq=", "\n".join(lines)))
    print("passes run = %d" % passes)

    row = re.compile(r"CODE-PTR seq=(\d+) target=([0-9A-F]+) found_at=([0-9A-F]+)")
    rows = []
    for ln in lines:
        m = row.search(ln)
        if m:
            rows.append((int(m.group(1)), m.group(2), int(m.group(3), 16)))

    print("GATE 1 instrument alive : CODE-PTR rows = %d" % len(rows))
    if not rows:
        print("         FAIL -- nothing seen, any absent is meaningless")
        return 1

    lo = min(a for _, _, a in rows)
    hi = max(a for _, _, a in rows)
    print("         found_at span   : 0x%08X .. 0x%08X   (range0 = 0x82400000..0x86000000)"
          % (lo, hi))

    # GATE 2 -- resolve one target so the reading is about real functions.
    addr_of = {}
    SET = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
    with io.open(REG, encoding="utf-8", errors="replace") as f:
        for ln in f:
            m = SET.search(ln)
            if m:
                addr_of.setdefault(int(m.group(1), 16), m.group(2))
    sample = sorted({t for _, t, _ in rows})[:3]
    resolved = [(t, addr_of.get(int(t, 16))) for t in sample]
    print("GATE 2 resolves to symbols :")
    for t, nm in resolved:
        print("         0x%s -> %s" % (t, nm if nm else "<<not a registered entry>>"))
    if not any(nm for _, nm in resolved):
        print("         INCONCLUSIVE -- targets do not resolve; could be data, not code ptrs")
    print()

    cnt = Counter(t for _, t, _ in rows)
    where = {}
    for _, t, a in rows:
        where.setdefault(t, a)
    hit = 0
    for k, note in WATCH.items():
        c = cnt.get(k, 0)
        if c:
            hit += 1
            print("  FOUND   %-10s x%-4d at 0x%08X   %s" % (k, c, where[k], note))
        else:
            print("  absent  %-10s              %s" % (k, note))
    print()
    if any(cnt.get(c, 0) for c in ("82A7D528", "82A7DD60", "82A7E930")):
        print("VERDICT: the slice-1 controls are visible here too, so this slice has")
        print("         tables and its absentees are meaningful.")
    else:
        print("VERDICT: the slice-1 controls are ALSO absent here => this 60 MB range")
        print("         contains no CODE-PTR tables at all, so its own absentees")
        print("         prove nothing either way.")
    return 0


if __name__ == "__main__":
    sys.exit(main())