#!/usr/bin/env python3
"""Is the guest's read of the never-allocated range a SINGLE pass or a REPEATING one?

Answers the question that decides the diagnosis:
  single pass  -> the guest is initialising an allocation the host never made
                  (host allocation too small / missing) -- fix the allocator
  repeating    -> the guest is in a loop that keeps touching it -- different bug

Method notes (these matter, this project has been burned by log statistics):
  * Eden's fault handler prints 1024 diagnostic lines per guest page fault, so raw
    line counts are an AMPLIFIER, not the guest's behaviour.  Everything below
    works on DISTINCT guest addresses and on the +4 step pattern between
    consecutive DISTINCT addresses, never on line counts.
  * Guest arena addresses appear in the log with the host base 0x100000000 added,
    so guest = host - 0x100000000.  Host addresses outside that arena are
    emulator bookkeeping and are excluded and counted separately.
"""
import re
import sys
from collections import Counter

LOG = sys.argv[1] if len(sys.argv) > 1 else (
    r"E:\AI\FH1_SWITCH\eden-test\runs\sweepfix-20261005-054804\eden_log.RUN.txt")

HOST_BASE = 0x100000000
ARENA_LO = 0x30000000
ARENA_HI = 0x40000000
GAP_LO = 0x30026000
GAP_HI = 0x3006A000

line_re = re.compile(
    r"^\[\s*([0-9.]+)\s*\].*?Unmapped (Read|Write)(\d+) @ (0x[0-9A-Fa-f]+)"
    r"(?:\s*=\s*(0x[0-9A-Fa-f]+))?")

gap_seq = []        # (t, kind, width, guest_addr) in log order, gap only
arena_other = 0
host_side = Counter()

with open(LOG, "r", encoding="utf-8", errors="replace") as fh:
    for raw in fh:
        m = line_re.search(raw)
        if not m:
            continue
        t = float(m.group(1))
        kind = m.group(2)
        width = int(m.group(3))
        addr = int(m.group(4), 16)
        if not (HOST_BASE <= addr < HOST_BASE + 0x40000000):
            host_side[addr >> 24] += 1     # emulator's own breadcrumbs
            continue
        guest = addr - HOST_BASE
        if not (ARENA_LO <= guest < ARENA_HI):
            arena_other += 1
            continue
        if GAP_LO <= guest < GAP_HI:
            gap_seq.append((t, kind, width, guest))

print("log:", LOG)
print("gap events (post-amplifier, guest arena only): %d" % len(gap_seq))
print("other guest-arena unmapped: %d" % arena_other)
print("host-side (emulator) unmapped, by 2^24 bucket: %s"
      % ", ".join("0x%X=%d" % (k << 24, v) for k, v in host_side.most_common(6)))
print()

if not gap_seq:
    print("NO GAP EVENTS -- check the address window constants against this run")
    sys.exit(0)

addrs = [a for (_, _, _, a) in gap_seq]
uniq = sorted(set(addrs))
pages = sorted(set(a & ~0xFFF for a in addrs))
print("distinct guest addresses : %d" % len(uniq))
print("span                     : %08X..%08X (%d bytes)"
      % (uniq[0], uniq[-1], uniq[-1] - uniq[0] + 1))
print("distinct pages           : %d  (expected %d for the whole 0x%X range)"
      % (len(pages), (GAP_HI - GAP_LO) // 4096, GAP_HI - GAP_LO))
print("page coverage            : %d/%d pages touched"
      % (len(pages), (GAP_HI - GAP_LO) // 4096))
print()

# --- how many TIMES is each address touched?  This is the whole question. ---
touch = Counter(addrs)          # maps ADDRESS -> times hit
hist = Counter(touch.values())
print("touch-count histogram (how many distinct addresses were hit N times):")
for n in sorted(hist):
    print("   %5d times -> %6d addresses" % (n, hist[n]))
# NOTE: Counter keys here are ADDRESSES, values are counts.  Testing `k > 1`
# on the key would test the address, not the count -- an earlier revision of this
# script did exactly that and printed 65615 repeated addresses from a histogram
# that said every address was hit once.
multi = sum(1 for _addr, c in touch.items() if c > 1)
print("addresses touched more than once: %d / %d" % (multi, len(touch)))
print()

# --- single pass or many?  reconstruct passes by monotonic run resets ---
passes = 1
drops = []
prev = addrs[0]
for a in addrs[1:]:
    if a < prev:
        passes += 1
        drops.append(a)
    prev = a
print("monotonic runs (= candidate passes over the range): %d" % passes)
if drops:
    print("   first 5 reset points (guest addrs where the sweep restarted): %s"
          % ", ".join("%08X" % d for d in drops[:5]))
print()

# --- per-page uniformity: 1024 per page is the amplifier's fingerprint ---
per_page = Counter(a & ~0xFFF for a in addrs)
pp = Counter(per_page.values())
print("events-per-page histogram:")
for n in sorted(pp):
    print("   %5d events/page -> %4d pages" % (n, pp[n]))
print()

# --- time span of the sweep ---
print("sweep time span: t=%.3f .. t=%.3f  (%.1f s)"
      % (gap_seq[0][0], gap_seq[-1][0], gap_seq[-1][0] - gap_seq[0][0]))
kinds = Counter("%s%d" % (k, w) for (_, k, w, _) in gap_seq)
print("kind/width mix: %s"
      % ", ".join("%s=%d" % (k, v) for k, v in kinds.most_common(8)))
print()

# --- verdict, with the amplifier explicitly ruled out first ---
pages_touched_once = sum(1 for p, c in per_page.items() if c == 1)
if passes == 1 and multi == 0:
    print("VERDICT: SINGLE PASS. Every address hit exactly once, in ascending order.")
    print("  -> the guest is doing a one-shot linear sweep (init/checksum/copy) over")
    print("     memory the host never allocated.  The allocation is too small or")
    print("     missing on the host side.  This is NOT a loop and NOT the amplifier:")
    print("     distinct-address analysis is immune to the 1024x log amplifier.")
elif multi == 0:
    print("VERDICT: %d separate passes, each address hit exactly once per pass." % passes)
else:
    print("VERDICT: REPEATING. %d addresses are hit more than once; the guest keeps"
          % multi)
    print("  returning to the range, so this is a loop, not a one-shot init.")
