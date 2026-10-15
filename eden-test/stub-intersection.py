#!/usr/bin/env python3
"""
stub-intersection.py -- which stubs did the guest actually call?

A stub in an emulator is harmless until the guest calls it. 2,403 of them in
this SDK, and "the guest touches 0 of 67 stubs" was a number from a different
subset entirely, so the only question worth asking is the intersection: stubs
that appear in the import ring.

This is the highest-leverage static check available for "the guest stopped
progressing": a void stub standing in for a release/deadline function means
the thing the guest is waiting for never happens, and it looks exactly like a
guest-side deadlock.

Usage:
    python stub-intersection.py [import-log] [--top N]
"""

import re
import subprocess
import sys
from collections import Counter

DEFAULT_IMPORT_LOG = (
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_imports.log"
)
SDK = r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"

RE_STUB = re.compile(r"REX_EXPORT_STUB\(__imp__(\w+)|REX_STUB\((\w+)")
RE_IMPORT = re.compile(r"IMP\s+__imp__(\w+)")

# Release/deadline side functions: the ones whose absence turns into a hang
# rather than a wrong value. Grouped so the report can say which kind of
# thing is missing instead of just naming it.
WATCH = {
    "release": ("KeReleaseMutant", "NtReleaseMutant", "KeReleaseSemaphore",
                "NtReleaseSemaphore", "KeSetEvent", "NtSetEvent",
                "KePulseEvent", "NtPulseEvent", "KeClearEvent", "NtClearEvent"),
    "timer":   ("NtCreateTimer", "NtSetTimerEx", "NtCancelTimer",
                "KeInitializeTimerEx", "KeSetTimer", "KeWaitForSingleObject"),
    "thread":  ("NtResumeThread", "KeResumeThread", "ExCreateThread",
                "ExTerminateThread", "KeSetBasePriorityThread"),
    "file":    ("NtReadFile", "NtWriteFile", "NtClose", "NtFlushFileBuffers",
                "NtDeviceIoControlFile", "NtSetInformationFile"),
    "wait":    ("KeWaitForSingleObject", "NtWaitForSingleObjectEx",
                "KeWaitForMultipleObjects", "NtWaitForMultipleObjectsEx"),
}


def collect_stubs():
    # Walk the tree rather than asking git: a stub that was never committed is
    # exactly the kind that is easy to miss, and the SDK here is a working
    # copy with local edits.
    import os
    found = {}
    for base, _dirs, files in os.walk(os.path.join(SDK, "src")):
        for name in files:
            if not name.endswith((".cpp", ".h")):
                continue
            path = os.path.join(base, name)
            try:
                with open(path, "r", encoding="utf-8", errors="replace") as fh:
                    text = fh.read()
            except OSError:
                continue
            for m in RE_STUB.finditer(text):
                stub = m.group(1) or m.group(2)
                found.setdefault(stub, path)
    return found


def main():
    args = sys.argv[1:]
    top = 40
    if "--top" in args:
        i = args.index("--top")
        top = max(1, int(args[i + 1]))
        del args[i:i + 2]
    log_path = args[0] if args else DEFAULT_IMPORT_LOG

    stubs = collect_stubs()
    print("stubs found in %s : %d" % (SDK, len(stubs)))
    if not stubs:
        print("*** no stubs found -- the search itself is broken, stop here")
        return 2

    counts = Counter()
    with open(log_path, "r", encoding="utf-8", errors="replace") as fh:
        for line in fh:
            m = RE_IMPORT.search(line)
            if m:
                counts[m.group(1)] += 1

    print("distinct imports in ring : %d" % len(counts))
    print("")

    hits = {name: n for name, n in counts.items() if name in stubs}
    if not hits:
        # Be precise about what this does and does not show. The import log is a
        # RING: every heartbeat re-appends the same rolling 256-entry tail, while
        # the authoritative call count is the cumulative IMPORTS total=N header.
        # On the run measured here that was 51,609 calls against 256 visible, so
        # 99.5% of the guest's kernel calls are NOT in this file.
        #
        # So "no stub in the tail" is NOT "the guest never called a stub" -- the
        # guest may well have called one in the calls that scrolled away, and a
        # stub returning an undefined r3 is exactly how a NULL gets into the
        # guest. Proving that needs a per-export call counter, which the ring
        # cannot provide. The title now writes one (IMPORT-TOTALS) on every
        # heartbeat; when it is present, prefer it over anything counted here.
        print(">>> No stub among the %d DISTINCT imports in the visible tail." % len(counts))
        print("    THIS IS NOT PROOF THAT THE GUEST NEVER CALLED A STUB.")
        print("    The log is a %d-entry ring; the real call count is the" % len(counts))
        print("    IMPORTS total=N header. Anything older has scrolled away.")
        return 0

    print("*** STUBS PRESENT IN THE VISIBLE TAIL: %d ***" % len(hits))
    print("    (again: only the ring is visible, so this is a lower bound)")
    print("")
    ranked = sorted(hits.items(), key=lambda kv: -kv[1])
    # The column is NOT a call count. counts[] accumulates one hit per *line*, and
    # every heartbeat re-appends the whole surviving tail, so a name that stays in
    # the tail is counted once per snapshot it survives. A name present in all 363
    # snapshots reads as "363 calls" while the guest may have made it 42 times.
    # This is the same artifact that produced "ExCreateThread: 710 calls" for a run
    # that created seven threads. Only dump_import_totals() can give real counts,
    # so label this for what it is.
    print("%8s  %s" % ("tail-hits", "name"))
    print("%8s  %s" % ("", "(lines in the ring file, NOT calls -- see header note)"))
    for name, n in ranked[:top]:
        kind = ""
        for group, members in WATCH.items():
            if name in members:
                kind = "   <-- %s" % group
                break
        print("%8d  %-44s%s" % (n, name, kind))
    if len(ranked) > top:
        print("... and %d more" % (len(ranked) - top))
    return 0


if __name__ == "__main__":
    sys.exit(main())
