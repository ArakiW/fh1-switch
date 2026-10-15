#!/usr/bin/env python3
"""Read the vtbl run and answer the one question that matters:

  is sub_82A74820 (the only function in the image that can KeSetEvent the
  job-queue drainer event 0x833165A0) present in ANY function-pointer table?

Two gates must both pass before an "absent" means anything, because this
project has been burned seven ways already:
  GATE 1 -- the probe must be able to see the class at all
           (kHostShaped was 4 GiB; a vtable entry is ~2.19 GB)
  GATE 2 -- coverage must be COMPLETE
           (1026 sweeps needed, a 100 s run did 69 = 6.7%)
An "absent" that fails either gate is printed as INCONCLUSIVE, never ABSENT.
"""
import io
import os
import re
import sys
from collections import Counter

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"


def read(p):
    with io.open(p, "r", encoding="utf-8", errors="replace") as f:
        return f.read().replace("\x00", "").splitlines()


def newest(prefix):
    cands = [d for d in os.listdir(RUNS) if d.startswith(prefix)]
    if not cands:
        return None
    cands.sort()
    return os.path.join(RUNS, cands[-1])


WATCH = {
    "sub_82A74820": "job-queue producer (only KeSetEvent for 0x833165A0)",
    "sub_82A748A0": "  ... its entry #2",
    "sub_82A748AC": "  ... its entry #3",
    "sub_82A748D4": "  ... its entry #4",
    "sub_82A748E4": "  ... its entry #5",
    "sub_82A746F8": "drainer thread entry (waits 0x833165A0)",
    "sub_82A7A280": "other frozen thread",
    "sub_82465EC0": "wait helper  (FN-WATCH POSITIVE CONTROL: entries=3)",
    "sub_82CC6478": "35x244 critical-section init walk",
    "sub_829FD808": "graphics bring-up top",
    "sub_82DCEC28": "function-pointer hop into the graphics chain",
}


def main():
    run = newest("vtbl")
    if not run:
        print("no vtbl run found")
        return 2
    log = os.path.join(run, "fh1_hostptr_scan.log")
    print("run  : %s" % os.path.basename(run))
    if not os.path.exists(log):
        print("no hostptr log yet")
        return 2
    lines = read(log)

    # ---- GATE 1: does the probe produce CODE-PTR rows at all? ----
    row_re = re.compile(r"CODE-PTR seq=(\d+) target=([0-9A-F]+) found_at=([0-9A-F]+)")
    rows = []
    for ln in lines:
        m = row_re.search(ln)
        if m:
            rows.append((int(m.group(1)), m.group(2), m.group(3)))
    print("GATE 1 (instrument alive) : CODE-PTR rows = %d" % len(rows))
    gate1 = len(rows) > 0
    print("           %s" % ("PASS" if gate1 else "FAIL -- probe produced nothing, any absent is meaningless"))
    if not gate1:
        return 1

    # ---- GATE 2: coverage ----
    seqs = [int(m.group(1)) for ln in lines
            for m in [re.search(r"HOSTPTR-SCAN seq=(\d+)", ln)] if m]
    sweeps_needed = None
    for ln in lines:
        m = re.search(r"sweeps=(\d+)", ln)
        if m:
            sweeps_needed = int(m.group(1))
            break
    passes = len(seqs)
    print("GATE 2 (coverage)        : passes done = %d" % passes)
    if sweeps_needed:
        pct = 100.0 * passes / sweeps_needed
        print("           sweeps needed = %d   coverage = %.1f%%" % (sweeps_needed, pct))
        gate2 = pct >= 99.0
    else:
        print("           sweeps needed = UNKNOWN -> cannot certify")
        gate2 = False
    print("           %s" % ("PASS" if gate2 else "FAIL -- partial scan, any absent is meaningless"))
    if not gate2:
        return 1

    # ---- the actual question ----
    counts = Counter(t for _, t, _ in rows)
    where = {}
    for _, t, a in rows:
        where.setdefault(t, a)
    print()
    print("distinct function-pointer targets found: %d" % len(counts))
    print()
    found_any = False
    for name, note in WATCH.items():
        key = name.split("_")[-1].upper()
        c = counts.get(key, 0)
        if c:
            found_any = True
            print("  FOUND   %-14s x%-5d at %s   %s" % (name, c, where[key], note))
        else:
            print("  absent  %-14s              %s" % (name, note))
    print()
    if found_any:
        print("VERDICT: at least one watched function IS referenced by a function-pointer")
        print("         table in the scanned range. Lane E's 'statically unreachable'")
        print("         is therefore FALSE for that entry -- vtable dispatch reaches it,")
        print("         and the question becomes why the guest never dispatches there.")
    else:
        print("VERDICT: none of the watched functions appear in any function-pointer")
        print("         table within a COMPLETE scan of 0x82000000-0x82400000.")
        print("         That is a real negative for THIS range only; .data outside it,")
        print("         or a table built at runtime rather than stored in the image,")
        print("         would still hide it.")
    return 0


if __name__ == "__main__":
    sys.exit(main())