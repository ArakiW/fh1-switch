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
# A whole row: name plus the note, so the width check sees what the emitter sees.
# The note is matched non-greedily up to the closing quote and allows escaped
# quotes, so a note containing \" does not desynchronise the parse.
_FULLROW = re.compile(r'\{\s*"([^"]+)"\s*,\s*"(.*?)"\s*\}')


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

def load_watch_notes():
    """Same live read as load_watch_table(), but keeping each row's note.

    Needed by the row-width check: the emitter's format string is
    "  %-14s entries=%-9u %s\n" into a fixed char[320], and a row that does not
    fit is SKIPPED rather than truncated. A skipped row reads exactly like a
    zero row, so its length has to be part of the gate, not a code-review habit.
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
    out = []
    for L in lines[start + 1:]:
        if L.strip().startswith("};"):
            break
        m = _FULLROW.search(L)
        if m:
            out.append((m.group(1), m.group(2)))
    return out

# Control names: one that certainly exists, one that certainly does not.
CONTROL_PRESENT = ["__savegprlr_29", "__restgprlr_27", "__imp__RtlEnterCriticalSection"]
CONTROL_ABSENT = ["sub_DEADBEEF", "sub_00000000"]

SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")


def main():
    WATCH = load_watch_table()
    print("kFnWatch table read live from %s: %d rows"
          % (os.path.basename(SRC), len(WATCH)))
    if not WATCH:
        print("VERDICT: UNUSABLE -- table parser returned zero rows")
        return 1
    # A parser regression that silently reads PART of the table would shrink
    # coverage without failing anything -- every remaining name still exists, every
    # remaining row still unique. So the row count is itself an assertion, not a
    # progress line. Bump this when rows are added; a drop means the parser broke.
    MIN_ROWS = 80
    if len(WATCH) < MIN_ROWS:
        print("VERDICT: UNUSABLE -- table parser read only %d rows (expected at least %d)."
              % (len(WATCH), MIN_ROWS))
        print("         A short read passes every name check below while checking a")
        print("         subset of the table. Fix the parser before trusting a PASS.")
        return 1

    # --- duplicate names: the check that needs NOTHING but the source table, so
    # it runs before the 20 MB registration table is even opened. See the long
    # note further down: this is exactly the class of defect that a missing tool
    # used to skip entirely.
    _dup_early = {}
    dups_early = []
    for idx, w in enumerate(WATCH):
        if w in _dup_early:
            dups_early.append((_dup_early[w], idx, w))
        else:
            _dup_early[w] = idx
    if dups_early:
        print("VERDICT: FAIL -- %d duplicated name(s), before any other check ran:"
              % len(dups_early))
        for first, second, w in dups_early:
            print("    %-16s row #%d is shadowed by row #%d -> prints 0 forever"
                  % (w, second, first))
        return 1
    print("DUPLICATE-NAME CHECK (first strcmp match wins; a repeat is a dead row):")
    print("  OK   no name appears twice among %d rows (checked before any other"
          % len(WATCH))
    print("       check ran, so nothing external can skip it)")
    print()

    if not os.path.exists(REG):
        print("MISSING: " + REG)
        return 2
    print("reading %s (%.1f MB) ..." % (os.path.basename(REG), os.path.getsize(REG) / 1048576.0))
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

    # --- duplicate names: SILENT-ZERO ROWS. --------------------------------------
    # FIRST, and ahead of anything that touches the 20 MB registration table.
    #
    # Ordering matters more than it looks (audit finding, 2026-10-19): the missing
    # `aarch64-none-elf-nm` incident returned before ANY check ran, so the one
    # defect class that produces a row indistinguishable from a measurement never
    # got looked at. This check needs only the source table, so nothing external
    # is allowed to short-circuit it.
    #
    # fh1_pc_sample() scans kFnWatch and `break`s on the first strcmp match, so a
    # name that appears twice yields ONE live counter plus one row that is 0 for
    # the entire run and prints exactly like a measurement. Three such rows were
    # live in the tree (sub_82C06AD8, sub_82CFCED0, sub_8240AC00) until 2026-10-17.
    # Existence in the registration table cannot catch this -- every one of those
    # names is a perfectly real symbol, which is exactly why the name check passed
    # while the table was lying.
    seen = {}
    dups = []
    for idx, w in enumerate(WATCH):
        if w in seen:
            dups.append((seen[w], idx, w))
        else:
            seen[w] = idx
    print("DUPLICATE-NAME CHECK (first strcmp match wins; a repeat is a dead row):")
    if not dups:
        print("  OK   no name appears twice among %d rows" % len(WATCH))
    else:
        for first, second, w in dups:
            print("  DUP  %-14s row #%d is shadowed by row #%d -> prints 0 forever"
                  % (w, second, first))
    print()

    # --- row width: the emitter prints "  %-14s entries=%-9u %s\n" into char[320]
    # and SKIPS the row when it does not fit. A dropped row is indistinguishable
    # from a zero row, which is the same failure as a duplicate name.
    WIDTH_FMT = "  %-14s entries=%-9u %s\n"
    notes = load_watch_notes()
    print("ROW-WIDTH CHECK (emitter drops rows that do not fit char[320]):")
    too_wide = []
    for w, note in notes:
        # worst case: a 10-digit u32 count
        need = len(WIDTH_FMT % (w, 4294967295, note))
        if need > 320:
            too_wide.append((w, need))
            print("  WIDE %-14s needs %d B, buffer is 320 -> row dropped when hot"
                  % (w, need))
    if not too_wide:
        print("  OK   every row fits char[320] even at entries=4294967295")
    print()

    if dups:
        print("VERDICT: FAIL -- %d shadowed row(s): a zero there means 'shadowed', not"
              % len(dups))
        print("         'never called'. Merge the notes into one row per name.")
        return 1
    if too_wide:
        print("VERDICT: FAIL -- %d row(s) can be dropped by the emitter at high counts."
              % len(too_wide))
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