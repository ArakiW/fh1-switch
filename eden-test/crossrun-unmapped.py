#!/usr/bin/env python3
"""Cross-run comparison of guest unmapped-access faults, rate-normalized.

The recorded "143,831 -> 1,184 (down 99.2%)" validation compared two runs that
did not last the same number of seconds. This re-measures all three from their
archived eden logs, on identical axes, so the comparison means something.
"""
import re
import sys
from pathlib import Path

RUNS = Path(r"E:\AI\FH1_SWITCH\eden-test\runs")
WANT = ["prio3b-20261003-135022", "hoststash-20261003-151310",
        "imptotals-20261003-163226"]

TS = re.compile(r"^\[\s*([0-9]+\.[0-9]+)\]")
UNM = re.compile(r"Unmapped (Read|Write)(\d+)")
ADDR = re.compile(r"@ (?:0x)?([0-9A-Fa-f]{16})")


def find_log(run: Path):
    for name in ("eden_log.RUN.txt", "eden_log.txt"):
        p = run / name
        if p.exists() and p.stat().st_size > 0:
            return p
    return None


def is_host_ptr(hexaddr: str) -> bool:
    """A 32-bit guest can never legitimately form an address >= 2^32."""
    return int(hexaddr, 16) >= 0x1_0000_0000


for name in WANT:
    run = RUNS / name
    log = find_log(run)
    if log is None:
        print(f"{name}: NO EDEN LOG")
        continue

    total = 0
    host = 0
    guest = 0
    near_null = 0
    t_first = None
    t_last = None
    t_first_host = None
    t_last_host = None
    t_end = 0.0

    with log.open("r", errors="replace") as fh:
        for line in fh:
            m = TS.match(line)
            if m:
                t = float(m.group(1))
                t_end = max(t_end, t)
            u = UNM.search(line)
            if not u:
                continue
            a = ADDR.search(line)
            if not a:
                continue
            total += 1
            if t_first is None:
                t_first = t
            t_last = t
            addr = a.group(1)
            v = int(addr, 16)
            if is_host_ptr(addr):
                host += 1
                if t_first_host is None:
                    t_first_host = t
                t_last_host = t
            elif v < 0x1000:
                near_null += 1
            else:
                guest += 1

    dur = t_end or 1e-9
    print(f"=== {name}  ({log.name}, {log.stat().st_size:,} B) ===")
    print(f"  span            : ts 0 .. {t_end:.2f} s")
    print(f"  total unmapped  : {total:,}")
    print(f"  rate            : {total/dur:8.1f} /s   <-- the comparable number")
    print(f"  host-range 0x21+: {host:,}  ({host/dur:7.1f}/s)"
          f"  window ts {t_first_host} .. {t_last_host}"
          if host else "  host-range 0x21+: 0")
    print(f"  near-null  <4KiB: {near_null:,}  ({near_null/dur:7.1f}/s)")
    print(f"  guest-legal     : {guest:,}  ({guest/dur:7.1f}/s)")
    print()
