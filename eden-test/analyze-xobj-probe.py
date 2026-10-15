#!/usr/bin/env python3
"""
analyze-xobj-probe.py -- read the XOBJ probe out of an Eden run and decide which
of three competing stories about the stuck wait is true.

Why a script: the three stories are distinguished by single hex words that a
human reading 1200 log lines reliably gets wrong, and getting it wrong is how
this round already went once.

  A. reuse           the host already had our signature in wait_list_flink when
                     the guest waited -> we resolved a real object and the
                     missing piece is somebody not calling KeSetEvent
  B. create-from-zero the header was all zeros -> we fabricated an event from a
                     struct the guest never initialized
  C. write-did-not-land
                     the POST line still does not read back the signature ->
                     our own StashHandle write is not visible where we look,
                     which is a completely different bug from A or B

Usage:
    python analyze-xobj-probe.py [path-to-fh1_trace.log]

Defaults to the Eden SD-card trace log.
"""

import re
import sys
from collections import OrderedDict

DEFAULT_LOG = (
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_trace.log"
)

# "XOBJ PRE host=0x100012340 as_type=-1 type=0 signal=0x0 flink=0x0 blink=0x0
#  branch=enter resolved=0"
RE_XOBJ = re.compile(
    r"XOBJ\s+(?P<tag>PRE|POST)\s+"
    r"host=(?P<host>0x[0-9a-fA-F]+)\s+"
    r"as_type=(?P<as_type>-?\d+)\s+"
    r"type=(?P<type>\d+)\s+"
    r"signal=(?P<signal>0x[0-9a-fA-F]+)\s+"
    r"flink=(?P<flink>0x[0-9a-fA-F]+)\s+"
    r"blink=(?P<blink>0x[0-9a-fA-F]+)\s+"
    r"branch=(?P<branch>\S+)\s+"
    r"resolved=(?P<resolved>\d+)"
)

# "KeWaitForSingleObject: guest=0x833165a0 host=0x100012340 timeout=-1 alertable=0"
RE_WAIT = re.compile(
    r"KeWaitForSingleObject:\s*guest=(?P<guest>0x[0-9a-fA-F]+)"
    r"(?:\s+host=(?P<host>0x[0-9a-fA-F]+))?"
)

RE_SET = re.compile(r"KeSetEvent:\s*guest=(?P<guest>0x[0-9a-fA-F]+)")

# kXObjSignature is fourcc('R','E','X','\0') stored big-endian.
SIGNATURE = 0x52455800


def read_lines(path):
    with open(path, "r", encoding="utf-8", errors="replace") as handle:
        return handle.read().splitlines()


def analyse(path):
    lines = read_lines(path)

    xobj = []          # (lineno, match)
    waits = OrderedDict()  # guest -> lineno
    guest_to_host = {}     # guest -> host
    host_to_guest = {}
    sets = OrderedDict()    # guest -> lineno
    had_host_field = False

    for n, line in enumerate(lines, 1):
        m = RE_XOBJ.search(line)
        if m:
            xobj.append((n, m))
            continue

        m = RE_WAIT.search(line)
        if m:
            guest = int(m.group("guest"), 16)
            if guest not in waits:
                waits[guest] = n
            host = m.group("host")
            if host:
                had_host_field = True
                guest_to_host[guest] = int(host, 16)
                host_to_guest[int(host, 16)] = guest
            continue

        m = RE_SET.search(line)
        if m:
            guest = int(m.group("guest"), 16)
            if guest not in sets:
                sets[guest] = n

    print("=" * 74)
    print("XOBJ probe analysis: %s" % path)
    print("=" * 74)
    print("")
    print("log lines            : %d" % len(lines))
    print("XOBJ probe lines     : %d" % len(xobj))
    print("distinct wait objects: %d" % len(waits))
    print("distinct set objects : %d" % len(sets))
    print("wait trace has host= : %s" % ("yes" if had_host_field else "NO"))
    print("")

    if not xobj:
        print(">>> NO XOBJ PROBE LINES AT ALL.")
        print("    The build under test does not contain the probe, or the probe")
        print("    never fired. Nothing below this line is evidence.")
        return 2

    # ---- classify every resolved address ------------------------------------
    by_host = OrderedDict()
    for n, m in xobj:
        host = int(m.group("host"), 16)
        by_host.setdefault(host, {})[m.group("tag")] = (n, m)

    print("--- every address GetNativeObject resolved ---")
    print("%-12s %-10s %-14s %-5s %-10s %-10s %s" % (
        "host", "guest", "branch", "type", "signal", "flink", "verdict"))
    for host, tags in by_host.items():
        guest = host_to_guest.get(host)
        guest_s = "0x%08x" % guest if guest is not None else "-"
        post = tags.get("POST")
        pre = tags.get("PRE")
        if post:
            m = post[1]
            branch = m.group("branch")
            typ = m.group("type")
            signal = m.group("signal")
            flink = int(m.group("flink"), 16)
        else:
            # Resolved but never returned: the call is still blocked inside.
            m = pre[1]
            branch = "NO-POST(blocked?)"
            typ = m.group("type")
            signal = m.group("signal")
            flink = int(m.group("flink"), 16)

        if flink == SIGNATURE:
            verdict = "stashed-ok"
        elif flink == 0:
            verdict = "Flink=0"
        else:
            verdict = "Flink=%#x" % flink

        print("%-12s %-10s %-14s %-5s %-10s %-10s %s" % (
            "0x%x" % host, guest_s, branch, typ, signal, "0x%x" % flink, verdict))

    # ---- the three stories --------------------------------------------------
    print("")
    print("--- verdict ---")

    never_posted = [h for h, t in by_host.items() if "POST" not in t]
    created_from_zero = []
    for h, tags in by_host.items():
        pre = tags.get("PRE")
        if not pre:
            continue
        m = pre[1]
        if (int(m.group("signal"), 16) == 0
                and int(m.group("flink"), 16) == 0
                and int(m.group("blink"), 16) == 0
                and int(m.group("type")) == 0):
            created_from_zero.append(h)

    stash_failed = []
    for h, tags in by_host.items():
        post = tags.get("POST")
        if not post:
            continue
        m = post[1]
        if m.group("branch") == "create" and int(m.group("flink"), 16) != SIGNATURE:
            stash_failed.append(h)

    print("  addresses resolved but never returned (call blocked inside) : %d"
          % len(never_posted))
    for h in never_posted:
        g = host_to_guest.get(h)
        print("      host=0x%x  guest=%s" % (h, "0x%08x" % g if g else "-"))
    print("  addresses whose header was ALL ZERO when first resolved    : %d"
          % len(created_from_zero))
    for h in created_from_zero:
        g = host_to_guest.get(h)
        print("      host=0x%x  guest=%s" % (h, "0x%08x" % g if g else "-"))
    print("  addresses where OUR OWN StashHandle write did not read back  : %d"
          % len(stash_failed))
    for h in stash_failed:
        print("      host=0x%x   <-- different bug entirely" % h)

    waited_never_set = [g for g in waits if g not in sets]
    print("  objects waited on but never KeSetEvent'd                    : %d"
          % len(waited_never_set))
    for g in waited_never_set:
        h = guest_to_host.get(g)
        hx = ("host=0x%x" % h) if h is not None else "host=?"
        print("      guest=0x%08x  %s" % (g, hx))

    print("")
    if stash_failed:
        print("  >> STORY C: our StashHandle write is not visible. Fix the write")
        print("     path first; A and B are both downstream of it.")
    elif created_from_zero and waited_never_set:
        overlapping = [g for g in waited_never_set
                       if guest_to_host.get(g) in created_from_zero]
        if overlapping:
            print("  >> STORY B confirmed: the guest waits on an object whose")
            print("     header was all zero, and never sets it. Guests waiting:")
            for g in overlapping:
                print("        guest=0x%08x" % g)
            print("     Next question is what the guest THINKS it is waiting for;")
            print("     making GetNativeObject fail here only moves the hang.")
        else:
            print("  >> Zero-header objects exist but none of them are the stuck")
            print("     one. The stuck object(s) are listed above; read their PRE")
            print("     line to see which story applies to them.")
    elif waited_never_set:
        print("  >> STORY A shape: objects are resolved properly but nobody")
        print("     signals the one the guest is blocked on.")
    else:
        print("  >> No object is waited on without a matching set. The wait is")
        print("     not the (only) blocker.")

    return 0


def main():
    path = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_LOG
    try:
        return analyse(path)
    except FileNotFoundError:
        print("log not found: %s" % path)
        return 2


if __name__ == "__main__":
    sys.exit(main())
