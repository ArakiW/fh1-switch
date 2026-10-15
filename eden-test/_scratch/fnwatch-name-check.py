#!/usr/bin/env python3
"""Verify every name in the FH1_WATCH kFnWatch table is a REAL symbol.

Why this check exists: the project's own memory records that `sub_<addr>` is
frequently NOT the real name -- 0x82A7DE0C is really `__savegprlr_29`. A new
probe keyed on a name that never occurs is a dead probe that still prints
zeroes, which is precisely the failure this project has hit repeatedly
(fh1_str_probe storing *p, log_noisy defaulting false, the WORKER-VTABLE
format-string mismatch, and the CALL-CENSUS entry-0-only watch list).

So: a watch name that does not exist in the authoritative registration table
would make the new FN-WATCH counter permanently report 0 for a reason that has
nothing to do with the guest. Fail loudly here instead.

Positive control: the script must also find at least one name it did NOT
search for and is expected to exist, so an all-zero result cannot be read as
"the file could not be parsed".
"""
import io
import os
import re
import sys

REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"

SRC = r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_switch_main_extdata.cpp"

_TABLE_OPEN = re.compile(r"static\s+constexpr\s+FnWatch\s+kFnWatch\s*\[\s*\]\s*=\s*\{")
_ROW = re.compile(r'\{\s*"([^"]+)"\s*,')


def load_watch_table():
    """Read the kFnWatch rows straight out of the source.

    This table used to be a hand-copied list in this script. It silently went
    stale: the table grew to 53 rows while the copy still held the original 14,
    so the checker happily passed while never looking at the rows that matter.
    A long-lived checker must read the thing it checks, never a copy of it.
    """
    with io.open(SRC, "r", encoding="utf-8", errors="replace") as f:
        lines = f.read().split("\n")
    start = None
    for i, L in enumerate(lines):
        if _TABLE_OPEN.search(L):
            start = i
            break
    if start is None:
        raise SystemExit("could not locate the kFnWatch table in " + SRC)
    names = []
    for L in lines[start + 1:]:
        if L.strip().startswith("};"):
            break
        m = _ROW.search(L)
        if m:
            names.append(m.group(1))
    return names

# Control names: one that certainly exists, one that certainly does not.
CONTROL_PRESENT = ["__savegprlr_29", "__restgprlr_27", "__imp__RtlEnterCriticalSection"]
CONTROL_ABSENT = ["sub_DEADBEEF", "sub_00000000"]

SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")


def main():
    if not os.path.exists(REG):
        print("MISSING: " + REG)
        return 2
    WATCH = load_watch_table()
    print("reading %s (%.1f MB) ..." % (os.path.basename(REG), os.path.getsize(REG) / 1048576.0))
    print("kFnWatch table read live from %s: %d rows"
          % (os.path.basename(SRC), len(WATCH)))
    if not WATCH:
        print("VERDICT: UNUSABLE -- table parser returned zero rows")
        return 1
    names = set()
    entries = {}
    total = 0
    with io.open(REG, "r", encoding="utf-8", errors="replace") as f:
        for line in f:
            m = SETFN.search(line)
            if not m:
                continue
            total += 1
            addr, nm = m.group(1), m.group(2)
            names.add(nm)
            entries.setdefault(nm, []).append(addr)

    print("parsed %d SetFunction() registrations, %d distinct symbol names"
          % (total, len(names)))
    print()

    # --- positive control: the parse must find names we did NOT go looking for ---
    ctrl_ok = [c for c in CONTROL_PRESENT if c in names]
    print("POSITIVE CONTROL (expected to be found):")
    for c in CONTROL_PRESENT:
        print("  %-32s %s" % (c, "FOUND" if c in names else "*** NOT FOUND ***"))
    print()
    ctrl_bad = [c for c in CONTROL_ABSENT if c in names]
    print("NEGATIVE CONTROL (expected to be absent):")
    for c in CONTROL_ABSENT:
        print("  %-32s %s" % (c, "*** WRONGLY FOUND ***" if c in names else "absent (correct)"))
    print()

    if len(ctrl_ok) != len(CONTROL_PRESENT):
        print("VERDICT: UNUSABLE -- the parse missed names that must exist, so any")
        print("         'not found' below is a broken extractor, not a missing symbol.")
        return 1
    if ctrl_bad:
        print("VERDICT: UNUSABLE -- a name that cannot exist was reported present.")
        return 1

    # --- the actual check ---
    missing = []
    print("FN-WATCH name check:")
    for w in WATCH:
        if w in names:
            addrs = entries[w]
            print("  OK   %-14s %d entr%s: %s"
                  % (w, len(addrs), "y" if len(addrs) == 1 else "ies", " ".join(addrs)))
        else:
            # It may exist as a DEFINE_REX_FUNC without SetFunction; report that too.
            missing.append(w)
            print("  MISS %-14s -- NOT in the registration table" % w)
    print()

    if missing:
        print("VERDICT: FAIL -- %d watch name(s) would make FN-WATCH permanently zero:"
              % len(missing))
        for m in missing:
            print("    " + m)
        return 1

    print("VERDICT: PASS -- all %d watch names are real registered symbols." % len(WATCH))
    return 0


if __name__ == "__main__":
    sys.exit(main())