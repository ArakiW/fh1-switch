"""Read one run's FH1 census log and answer the fnw57 four-way discriminator.

Usage:  python fnw57-read.py <run-tag> [<run-tag> ...]
        (tags are directory names under eden-test/runs/)

The discriminator, for the thread that is supposed to release Semaphore F80003C4:

  sub_8255AE10    == 0              the worker thread body never ran at all
  sub_824843E8    == 0              it ran the lazy init but never reached the BE4 poll
  sub_824843E8 > 0, sub_82A6D810 > 0, sub_824A2D88 == 0, flag byte == 0
                                    => PARKED IN THE SPIN.  sub_82A6D810 is the
                                       iteration counter (one call per spin pass),
                                       so it should be enormous next to everything else.
  sub_824A2D88    > 0              the sole clearer of the flag ran; the spin is not
                                       the hang and the search must move on.

Everything is printed with its beat number and measured elapsed time, so a block can
be placed on a wall clock.  A row that is missing is reported as MISSING rather than
as 0 -- with the shadowed-row class of bug in this project's history, "absent" and
"zero" must never print the same way.
"""
import os
import re
import sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"

# accepts both the pre-2026-10-17 header and the one carrying beat=/t=
HDR = re.compile(r"^FN-WATCH cumulative entries(?: beat=(\d+) t=(\d+)\.(\d+) s)?")
ROW = re.compile(r"^\s{2}(sub_[0-9A-Fa-f]+)\s+entries=(\d+)\s?(.*)$")
TOT = re.compile(r"^\s{2}fn_watch_total=(\d+)\s+rows=(\d+)")
# The emitter's lines are "SPINFLAG 8321F804 = 1 (...)" and "SPINFLAG win 8321F800: ...".
# The first version of this pattern was r"^SPINFLAG (\w+) ([0-9A-F]{8}) = (\d+)", i.e. it
# expected a LABEL token before the address -- which does not exist in the format.
# It therefore matched nothing and every block printed flag=- on a run where the
# value was sitting in the log in plain text. A reader that cannot see its own
# input is worse than no reader, because "-" reads like "not measured".
SPIN = re.compile(r"^SPINFLAG\s+([0-9A-F]{8})\s*=\s*(\d+)")

DISC = ("sub_8255AE10", "sub_824843E8", "sub_82A6D810", "sub_824A2D88",
        "sub_824866F0", "sub_823ED888", "sub_82C00E50", "sub_82474F98")


def blocks(path):
    """Split the log into report blocks, each with its header time and its rows."""
    out, cur = [], None
    with open(path, "r", encoding="latin-1", errors="replace") as fh:
        for n, L in enumerate(fh, 1):
            m = HDR.match(L)
            if m:
                cur = {"line": n, "beat": None, "t": None, "rows": {}, "tot": None,
                       "spin": []}
                out.append(cur)
                if m.group(1):
                    cur["beat"] = int(m.group(1))
                    cur["t"] = int(m.group(2)) + int(m.group(3)) / 1000.0
                continue
            if cur is None:
                continue
            m = ROW.match(L)
            if m:
                # first occurrence wins, mirroring fh1_pc_sample's break
                cur["rows"].setdefault(m.group(1), int(m.group(2)))
                continue
            m = TOT.match(L)
            if m:
                cur["tot"] = (int(m.group(1)), int(m.group(2)))
                continue
            m = SPIN.match(L)
            if m:
                cur["spin"].append((m.group(1), int(m.group(2))))
                continue
    return out


def main():
    tags = sys.argv[1:]
    if not tags:
        print(__doc__)
        return 2
    for tag in tags:
        p = os.path.join(RUNS, tag, "fh1_call_census.log")
        print("=" * 92)
        print(tag)
        if not os.path.exists(p):
            print("  NO CENSUS LOG at " + p)
            continue
        bs = blocks(p)
        if not bs:
            print("  0 FN-WATCH blocks")
            continue
        timed = [b for b in bs if b["beat"] is not None]
        print("  %d blocks, %d carry a time axis%s"
              % (len(bs), len(timed),
                 "" if len(timed) == len(bs)
                 else "   <<< %d blocks have NO time axis (pre-fix build)" % (len(bs) - len(timed))))
        last = bs[-1]
        print("  last block: line %d  beat=%s  t=%s  fn_watch_total=%s"
              % (last["line"], last["beat"], last["t"], last["tot"]))
        print()
        print("  --- fnw57 discriminator, LAST block ---")
        for k in DISC:
            if k in last["rows"]:
                print("    %-14s entries=%d" % (k, last["rows"][k]))
            else:
                print("    %-14s MISSING ROW (not the same as zero)" % k)
        print()
        print("  --- spin flag byte 0x8321F804 per block (last 12) ---")
        for b in bs[-12:]:
            vals = {a: v for a, v in b["spin"] if a == "8321F804"}
            print("    beat=%-6s t=%-9s flag=%s" % (b["beat"], b["t"], vals.get("8321F804", "-")))
        print()
        print("  --- discriminator time series (beat, t, then the four key rows) ---")
        print("    %-6s %-9s %10s %10s %10s %10s" % ("beat", "t", "8255AE10", "824843E8",
                                                    "82A6D810", "824A2D88"))
        for b in bs[-16:]:
            print("    %-6s %-9s %10s %10s %10s %10s"
                  % (b["beat"], b["t"], b["rows"].get("sub_8255AE10", "-"),
                     b["rows"].get("sub_824843E8", "-"),
                     b["rows"].get("sub_82A6D810", "-"),
                     b["rows"].get("sub_824A2D88", "-")))
        print()
        # verdict, stated only from what is present
        v = last["rows"]
        spinflag = None
        for a, val in last["spin"]:
            if a == "8321F804":
                spinflag = val
        if not v.get("sub_8255AE10"):
            verdict = "NO VERDICT: the worker thread body has 0 entries. Either it never ran,\n" \
                      "            or this run is a degenerate sample (see the time series)."
        elif not v.get("sub_824843E8"):
            verdict = "thread ran, lazy init done, BE4 poll never reached -> look earlier"
        elif v.get("sub_82A6D810", 0) > 1000 and not v.get("sub_824A2D88"):
            verdict = ("PARKED IN THE BE4 SPIN (sub_82A6D810=%d iterations, "
                       "sole clearer never dispatched)" % v["sub_82A6D810"])
        elif v.get("sub_824A2D88"):
            verdict = "the flag's sole clearer DID run; BE4 is not the hang"
        else:
            verdict = "sub_824843E8 ran but sub_82A6D810 is small -> the poll body did not spin"
        print("  VERDICT: " + verdict)
        if spinflag is not None:
            print("  spin flag byte = %d  (0 => the `beq` branches back forever; "
                  "non-zero => it falls through)" % spinflag)
        print()
    return 0


if __name__ == "__main__":
    sys.exit(main())
