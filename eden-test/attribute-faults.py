#!/usr/bin/env python3
"""Attribute guest unmapped-page faults to host code, using Eden's backtrace.

Why this exists: the guest is dereferencing a leaked host pointer (0x21xxxxxxxxxx,
a Windows process address, impossible for a 32-bit guest) in a ~290/s loop. The
leaked VALUE never appears in any of our own logs -- not the import ring, not the
crash log, not the trace -- so no in-tree instrument can name the code responsible.
Eden can, but only with cpuopt_ignore_memory_aborts=false, which suppresses the
backtrace by default.

Reads the archived eden log of one run, groups the backtrace frames that follow
unmapped-access lines, and reports which host frames dominate.
"""
import re
import sys
from collections import Counter
from pathlib import Path

UNM = re.compile(r"Unmapped (Read|Write)(\d+)")
ADDR = re.compile(r"@ (?:0x)?([0-9A-Fa-f]{16})")
FRAME = re.compile(r"0x[0-9A-Fa-f]{16}")
# Eden prints the backtrace as indented frame lines under the fault line.
TAG = re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]\s+(\S+)\s")


def main(path: Path, top: int = 25):
    faults = 0
    bt_faults = 0
    first_t = None
    last_t = None
    first_bt_t = None
    # host frame -> how many fault backtraces contain it
    frames = Counter()
    # full signature (ordered frame list) -> count
    sigs = Counter()
    addr_clusters = Counter()
    cur = None  # frames collected for the fault we are inside of
    cur_addr = None
    cur_t = None

    with path.open("r", errors="replace") as fh:
        for line in fh:
            u = UNM.search(line)
            if u:
                faults += 1
                m = TAG.match(line)
                if m:
                    t = float(m.group(1))
                    if first_t is None:
                        first_t = t
                    last_t = t
                    cur_t = t
                a = ADDR.search(line)
                cur_addr = int(a.group(1), 16) if a else None
                if cur_addr is not None:
                    addr_clusters[cur_addr >> 20] += 1  # 1 MiB clusters
                cur = []
                continue

            if cur is not None:
                f = FRAME.findall(line)
                if f:
                    cur.extend(f)
                    continue
                # a non-frame, non-fault line closes the current backtrace
                if cur:
                    bt_faults += 1
                    if first_bt_t is None:
                        first_bt_t = cur_t
                    uniq = []
                    for fr in cur:
                        if fr not in uniq:
                            uniq.append(fr)
                    sig = " <- ".join(uniq[:12])
                    sigs[sig] += 1
                    for fr in uniq:
                        frames[fr] += 1
                cur = None

    print(f"=== {path.name} ({path.stat().st_size:,} B) ===")
    print(f"  unmapped faults      : {faults:,}")
    print(f"  faults with a backtrace: {bt_faults:,}"
          f"  ({100.0*bt_faults/faults:.1f}%)" if faults else "")
    if first_t is not None:
        print(f"  fault window         : t={first_t} .. {last_t}")
    if first_bt_t is not None:
        print(f"  first backtraced fault: t={first_bt_t}")

    if not frames:
        print("\n  NO BACKTRACES FOUND.")
        print("  Check: cpuopt_ignore_memory_aborts=false was actually applied,")
        print("  and that the log_filter passed to the runner includes the class")
        print("  that emits them. A filtered-out line is indistinguishable from a")
        print("  line nobody wrote.")
        return

    print(f"\n  --- top {top} host frames present in fault backtraces ---")
    for fr, n in frames.most_common(top):
        print(f"    {n:8,}  {fr}")

    print(f"\n  --- top 12 distinct backtrace signatures ---")
    for sig, n in sigs.most_common(12):
        print(f"    {n:8,}  {sig}")

    print(f"\n  --- fault address clusters (1 MiB) ---")
    for base, n in addr_clusters.most_common(10):
        print(f"    {n:8,}  0x{base << 20:012X}xxxx")


if __name__ == "__main__":
    target = Path(sys.argv[1])
    n = int(sys.argv[2]) if len(sys.argv) > 2 else 25
    main(target, n)
