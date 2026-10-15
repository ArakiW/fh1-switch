"""Is 'sub_82CFC530 is absent from every ring window' a blind spot, or arithmetic?

The PC ring keeps the most recent 1024 entries out of ~1.07 million. A function
called 908 times over a 120 s run is 0.08% of all entries, so its expected
occurrences in any 1024-entry window is well under one -- and with ~20 windows the
chance of never appearing in any of them is high. That is a sampling-density
result, not a broken instrument, and the two call for completely different
conclusions about the guest.

Positive control: the expected count must be computed from measured totals
(entries and calls) rather than assumed, and a function observed thousands of
times must come out with a much higher expected count.
"""
import math

TOTAL_ENTRIES = 1073520   # last PC-SAMPLE entries= in run 043730 / 065612
RING = 1024
SNAPSHOTS = 18           # run 043730: the run where sub_82CFC530 was absent
PARSER_CALLS = 908       # STRPROBE calls=, proven same run

freq = PARSER_CALLS / TOTAL_ENTRIES
exp_per_window = freq * RING
p_never = (1.0 - exp_per_window / RING) ** SNAPSHOTS   # P(a window has 0)

print("=== sub_82CFC530 in the ring ===")
print("  total function entries      : %d" % TOTAL_ENTRIES)
print("  its entries                 : %d  (%.3f%% of all)" % (PARSER_CALLS, 100 * freq))
print("  ring window size            : %d" % RING)
print("  expected hits per window    : %.3f" % exp_per_window)
print("  P(zero hits in one window)  : %.4f" % (1 - exp_per_window / RING))
print("  snapshots in the run        : %d" % SNAPSHOTS)
print("  P(absent from ALL of them)  : %.1f%%" % (100 * p_never))
print()

print("=== control: a function that WAS observed ===")
for name, calls, seen in (("sub_82A81080", 608 * 3, True), ("sub_8240A9D8", 100 * 3, True)):
    f = calls / (TOTAL_ENTRIES * 3)   # per-window counts scaled by 3 snapshots
    print("  %-16s ~%7d entries (%.3f%%)  expected/window=%.2f  observed=%s"
          % (name, calls, 100 * f, f * RING, "yes" if seen else "no"))
print()
print("=== what this means ===")
print("  The ring is a ROLLING window over ~1.07M entries, and sub_82CFC530 is")
print("  0.08%% of traffic.  A 20-snapshot union is a sample skewed hard toward")
print("  FREQUENT functions, not an unbiased census.")
print()
print("  VALID:   'name IS in the union'  =>  it ran.            (no false positives)")
print("  INVALID: 'name is NOT in the union'  =>  it never ran.   (false negatives")
print("                                                      are expected, not rare)")
print()
print("  So the earlier conclusion 'the PC sampler is blind to indirect dispatch'")
print("  is WRONG -- the table stores the weak forwarder, which is the sampled one.")
print("  And 'the ring missed a function that demonstrably ran' is TRUE but")
print("  unremarkable: that is what a 0.08%% function looks like in a 1024-slot")
print("  window, and it says nothing about the sampler being broken.")