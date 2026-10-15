#!/usr/bin/env python3
"""Chief lane: parse fh1_crash.log thread heartbeats.

Goal: decide whether the single surviving guest thread is SPINNING
(progressing) or WAITING (frozen). Read the register fields across every
heartbeat block and report the trajectory.
"""
import io
import os
import re
import sys
from collections import Counter, OrderedDict

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/guestaddr-20261007-20261007-132304"
LOG = os.path.join(RUN, "fh1_crash.log")


def read_text(path):
    # UTF-8 with possible BOM; tolerate CRLF and stray NUL padding.
    with io.open(path, "r", encoding="utf-8-sig", errors="replace") as f:
        return f.read().replace("\x00", "")


def main():
    if not os.path.exists(LOG):
        print("MISSING: %s" % LOG)
        return 1
    text = read_text(LOG)
    lines = text.splitlines()

    print("=== FILE ===")
    print("path=%s" % LOG)
    print("bytes=%d lines=%d" % (os.path.getsize(LOG), len(lines)))

    # --- loose census first, then refine (never trust one regex shape) ---
    loose = Counter()
    for ln in lines:
        s = ln.strip()
        if not s:
            continue
        loose[s.split()[0]] += 1
    print()
    print("=== LOOSE first-token census (top 30) ===")
    for tok, n in loose.most_common(30):
        print("%8d  %s" % (n, tok))

    # --- thread records ---
    # Shape observed:  '  '' F-handle=F8000014 guest=30012018 run lr=82CBB560 r30=... r31=... disp=... indir=...'
    th_re = re.compile(
        r"F-handle=(?P<fh>[0-9A-Fa-f]+)\s+"
        r"guest=(?P<guest>[0-9A-Fa-f]+)\s+"
        r"run\s+lr=(?P<lr>[0-9A-Fa-f]+)\s+"
        r"r30=(?P<r30>[0-9A-Fa-f]+)\s+"
        r"r31=(?P<r31>[0-9A-Fa-f]+)\s+"
        r"disp=(?P<disp>[0-9A-Fa-f]+)\s+"
        r"indir=(?P<indir>[0-9A-Fa-f]+)"
    )
    recs = []
    for i, ln in enumerate(lines, 1):
        m = th_re.search(ln)
        if m:
            recs.append((i, m.groupdict()))

    print()
    print("=== THREAD RECORDS: %d ===" % len(recs))
    if not recs:
        print("  (no matches -- dump the THREADS sections verbatim instead)")
    for idx, (lnno, d) in enumerate(recs):
        g = lambda k: int(d[k], 16)
        print(
            "%4d line=%-7d fh=%s guest=%s lr=%08X r30=%08X r31=%08X disp=%s indir=%s"
            % (idx, lnno, d["fh"], d["guest"], g("lr"), g("r30"), g("r31"), d["disp"], d["indir"])
        )

    # --- per-thread distinct values ---
    print()
    print("=== DISTINCT VALUES PER FIELD ===")
    for key in ("fh", "guest", "lr", "r30", "r31", "disp", "indir"):
        vals = Counter(r[1][key] for r in recs)
        items = vals.most_common()
        print("  %-6s distinct=%d  %s" % (key, len(vals), items[:12]))

    # --- r31 trajectory per thread ---
    print()
    print("=== r31 TRAJECTORY PER THREAD (hex + signed delta) ===")
    by_guest = OrderedDict()
    for lnno, d in recs:
        by_guest.setdefault(d["guest"], []).append((lnno, int(d["r31"], 16), int(d["lr"], 16), int(d["r30"], 16)))
    for guest, seq in by_guest.items():
        print("  guest=%s  samples=%d" % (guest, len(seq)))
        prev = None
        deltas = Counter()
        for lnno, r31, lr, r30 in seq:
            if prev is None:
                print("    line=%-7d r31=%08X lr=%08X r30=%08X" % (lnno, r31, lr, r30))
            else:
                d = r31 - prev
                deltas[d] += 1
                print(
                    "    line=%-7d r31=%08X lr=%08X r30=%08X  delta=%+d (0x%X)"
                    % (lnno, r31, lr, r30, d, d & 0xFFFFFFFF)
                )
            prev = r31
        print("    delta histogram: %s" % deltas.most_common(12))

    # --- STACK dumps ---
    print()
    print("=== STACK DUMPS ===")
    stack_re = re.compile(r"STACK\s+(?P<fh>[0-9A-Fa-f]+)\s+sp=(?P<sp>[0-9A-Fa-f]+)")
    st_re = re.compile(r"\[(?P<at>[0-9A-Fa-f]+)\]=(?P<val>[0-9A-Fa-f]+)")
    stacks = []
    cur = None
    for ln in lines:
        sm = stack_re.search(ln)
        if sm:
            cur = {"fh": sm.group("fh"), "sp": int(sm.group("sp"), 16), "slots": []}
            stacks.append(cur)
            continue
        vm = st_re.search(ln)
        if vm and cur is not None:
            cur["slots"].append((int(vm.group("at"), 16), int(vm.group("val"), 16)))
    print("  stack dumps=%d" % len(stacks))
    for i, s in enumerate(stacks[:12]):
        print("  [%d] fh=%s sp=%08X slots=%d" % (i, s["fh"], s["sp"], len(s["slots"])))
        for at, val in s["slots"]:
            print("        sp+%#06x = %08X" % (at - s["sp"], val))

    # --- STUCK-STRUCT ---
    print()
    print("=== STUCK-STRUCT blocks ===")
    for i, ln in enumerate(lines):
        if "STUCK-STRUCT" in ln:
            print("  line=%d  %s" % (i + 1, ln.strip()))
            # print the following non-empty field lines
            j = i + 1
            shown = 0
            while j < len(lines) and shown < 40:
                s2 = lines[j].strip()
                if s2.startswith("+0x") or s2.startswith("+0X"):
                    print("        %s" % s2)
                    shown += 1
                elif s2:
                    break
                j += 1

    # --- other tagged diagnostics ---
    print()
    print("=== NON-THREAD, NON-SLOT DIAGNOSTIC LINES ===")
    diag_re = re.compile(r"(CRASH|ASSERT|EXCEPTION|SIGSEGV|ABORT|FATAL|WATCHDOG|TIMEOUT|HALT|DEADLOCK|STUCK|WARN|BOOT|STAGE|MILESTONE)", re.I)
    seen = Counter()
    for i, ln in enumerate(lines, 1):
        s = ln.strip()
        if diag_re.search(s):
            seen[s] += 1
    for s, n in seen.most_common(60):
        print("%6d  %s" % (n, s[:200]))

    return 0


if __name__ == "__main__":
    sys.exit(main())