"""Does the literal two-byte string b" G" exist in the linked ELF?

The handle census printed `by= G` (raw bytes 20 47) for 23 allocations, including
BOTH semaphores in the deadlock (F80003C4 and F8000404). Real function names appear
correctly everywhere else, so the accessor works -- this one value is not a name.

Two possibilities, and they mean very different things:
  (a) " G" is a genuine string literal somewhere in the binary -> g_cur_guest_fn was
      set to it, and it is a real (if odd) marker of where allocation happened.
  (b) it is not in the binary at all -> the pointer was bogus at that moment, and the
      honest statement is "the accessor could not name it", not "created by G".

This settles which, without another rebuild.
"""
import re
import sys

ELF = r"E:/AI/FH1_SWITCH/out/fh1-trace/fh1-switch.elf"

data = open(ELF, "rb").read()
print("ELF bytes = %d (%.1f MB)" % (len(data), len(data) / 1048576.0))

target = b" G"
idxs = []
start = 0
while True:
    i = data.find(target, start)
    if i < 0:
        break
    # only count occurrences that are followed by a NUL, i.e. real C strings
    if i + 2 < len(data) and data[i + 2] == 0:
        idxs.append(i)
    start = i + 1
print("occurrences of %r followed by NUL: %d" % (target, len(idxs)))
for i in idxs[:10]:
    lo = max(0, i - 24)
    print("  @0x%08X  context=%r" % (i, data[lo:i + 24]))

# Sanity: a known function-name literal must be findable, or this method is useless.
for lit in (b"sub_82A7CEF0\x00", b"__savegprlr_27\x00", b"FN-WATCH cumulative", b"created_by="):
    print("  sanity %-26r -> %s" % (lit, "FOUND" if data.find(lit) >= 0 else "*** NOT FOUND ***"))
