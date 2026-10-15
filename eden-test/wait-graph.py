#!/usr/bin/env python3
"""
wait-graph.py -- read the WAIT in/out probe and answer the two questions a
thread dump cannot.

  1. Blocked or spinning?  A thread dump shows the same guest `lr` whether a
     thread is parked inside a wait or looping back to the same call site,
     because the recompiled code assigns ctx.lr BEFORE the call. The probe
     pairs "WAIT in" with "WAIT out", so an object with an `in` and no `out`
     is genuinely parked and one that keeps pairing is a busy retry.

  2. Who owns each handle?  A handle value names no function. The creator's
     return address does, and the waiter's return address does, so the pair
     (creator lr, waiter lr) is the lead: the releaser is somewhere in the
     creator's call graph.

Usage:
    python wait-graph.py [path-to-fh1_trace.log]
"""

import os
import re
import subprocess
import sys
from collections import OrderedDict, defaultdict

DEFAULT_LOG = (
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_trace.log"
)
RESOLVER = os.path.join(os.path.dirname(os.path.abspath(__file__)),
                        "resolve-guest-addr.py")

RE_WAIT_IN = re.compile(
    r"WAIT in\s+obj=(?P<obj>0x[0-9a-fA-F]+)\s+handle=(?P<handle>0x[0-9a-fA-F]+)\s+"
    r"lr=(?P<lr>0x[0-9a-fA-F]+)\s+timeout_ms=(?P<timeout>-?\d+)\s+alertable=(?P<alertable>\d+)")
RE_WAIT_OUT = re.compile(
    r"WAIT out\s+obj=(?P<obj>0x[0-9a-fA-F]+)\s+handle=(?P<handle>0x[0-9a-fA-F]+)\s+"
    r"result=(?P<result>-?\d+)\s+timeout_ms=(?P<timeout>-?\d+)")
RE_CREATE_SEM = re.compile(
    r"NtCreateSemaphore: from lr=(?P<lr>0x[0-9a-fA-F]+) count=(?P<count>\d+) limit=(?P<limit>\d+)")
RE_CREATE_EVT = re.compile(
    r"NtCreateEvent: from lr=(?P<lr>0x[0-9a-fA-F]+) type=(?P<type>\d+) initial=(?P<initial>\d+)")

# Infinite waits report as the signed max of milliseconds.
INFINITE_MS = 9223372036854775807


def resolve(addr):
    """Best-effort guest address -> recompiled function name."""
    try:
        out = subprocess.run([sys.executable, RESOLVER, addr],
                             capture_output=True, text=True, timeout=60).stdout
    except Exception:
        return "?"
    m = re.search(r"host=(sub_[0-9A-Fa-f]+)", out)
    if m:
        return m.group(1)
    m = re.search(r"containing:.*?host=(sub_[0-9A-Fa-f]+)", out)
    if m:
        return m.group(1) + " (nearest)"
    return "?"


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_LOG
    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.read().splitlines()

    ins = []           # (lineno, match)
    outs = defaultdict(list)   # handle -> [lineno]
    sem_creators = []   # (lineno, lr)
    evt_creators = []

    for n, line in enumerate(lines, 1):
        m = RE_WAIT_IN.search(line)
        if m:
            ins.append((n, m))
            continue
        m = RE_WAIT_OUT.search(line)
        if m:
            outs[m.group("handle").lower()].append(n)
            continue
        m = RE_CREATE_SEM.search(line)
        if m:
            sem_creators.append((n, m.group("lr")))
            continue
        m = RE_CREATE_EVT.search(line)
        if m:
            evt_creators.append((n, m.group("lr")))

    print("=" * 74)
    print("WAIT graph: %s" % path)
    print("=" * 74)
    print("")
    print("log lines                : %d" % len(lines))
    print("WAIT in lines            : %d" % len(ins))
    print("WAIT out lines           : %d" % sum(len(v) for v in outs.values()))
    print("NtCreateSemaphore probes : %d" % len(sem_creators))
    print("NtCreateEvent probes     : %d" % len(evt_creators))
    print("")

    if not ins:
        print(">>> NO WAIT PROBE LINES. The build under test has no probe, or it")
        print("    never fired. Everything below would be a statement about nothing.")
        return 2

    # ---- blocked vs spinning -------------------------------------------------
    by_handle = OrderedDict()
    for n, m in ins:
        by_handle.setdefault(m.group("handle").lower(), []).append((n, m))

    print("--- per handle: entered, returned, verdict ---")
    print("%-12s %7s %7s  %-12s %-9s %s" % (
        "handle", "in", "out", "timeout_ms", "alertable", "verdict"))
    blocked = []
    for handle, entries in by_handle.items():
        n_in = len(entries)
        n_out = len(outs.get(handle, []))
        first = entries[0][1]
        timeout = int(first.group("timeout"))
        alertable = first.group("alertable")
        infinite = timeout >= INFINITE_MS or timeout < 0
        t_s = "infinite" if infinite else str(timeout)
        if n_in > n_out:
            verdict = "BLOCKED (%d in, %d out)" % (n_in, n_out)
            blocked.append((handle, entries))
        elif n_out:
            verdict = "returns (%d in, %d out)" % (n_in, n_out)
        else:
            verdict = "?"
        print("%-12s %7d %7d  %-12s %-9s %s" % (handle, n_in, n_out, t_s, alertable, verdict))

    # ---- who waits, who creates ---------------------------------------------
    print("")
    print("--- wait sites (guest lr -> function) ---")
    seen = set()
    for handle, entries in by_handle.items():
        for _n, m in entries:
            lr = m.group("lr")
            key = (handle, lr)
            if key in seen:
                continue
            seen.add(key)
            print("  handle=%s waited from lr=%s  %s"
                  % (handle, lr, resolve(lr)))

    print("")
    print("--- creation sites (guest lr -> function) ---")
    for label, entries in (("NtCreateSemaphore", sem_creators),
                           ("NtCreateEvent", evt_creators)):
        if not entries:
            continue
        print("  %s:" % label)
        done = set()
        for _n, lr in entries:
            if lr in done:
                continue
            done.add(lr)
            print("    created from lr=%s  %s" % (lr, resolve(lr)))

    print("")
    print("--- reading ---")
    if blocked:
        print("  %d object(s) entered a wait that never returned." % len(blocked))
        for handle, entries in blocked:
            lrs = {m.group("lr") for _n, m in entries}
            print("    handle=%s  entered %d time(s) from lr(s) %s"
                  % (handle, len(entries), ", ".join(sorted(lrs))))
        print("")
        print("  These are real blocks, not a retry loop: for each, an `in` with no")
        print("  matching `out`. The releaser is somewhere in the call graph of the")
        print("  creation site above; searching for who releases THAT is the next step.")
    else:
        print("  every wait returned. Nothing is parked; the guest was looping or")
        print("  making progress, and the frozen counters need a different explanation.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
