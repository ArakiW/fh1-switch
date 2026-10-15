#!/usr/bin/env python3
"""Why did the full-workspace sweep miss fh1_waiter_search.cpp?

Hypothesis: the sweep's binary guard `if b"\x00" in blob[:8192]: skip` classified
a real C++ source file as binary, because the file contains a NUL byte near the
start (an embedded literal, or a UTF-16/encoding artefact from how it was written).

This matters beyond the one file: a blind spot that swallowed a known-present
source is a broken instrument, and the positive control did NOT catch it -- the
control string happened to live in a file the guard happened to accept.

Prints: NUL offset, byte histogram of the first 8 KiB, and the file's declared
encoding, plus a re-run of the guard decision so the verdict is a fact and not a
guess.
"""
import collections
import sys

F = r"E:\AI\FH1_SWITCH\projects\nro-slimming\src\fh1_waiter_search.cpp"

with open(F, "rb") as f:
    blob = f.read()

print("file      : %s" % F)
print("size      : %d bytes" % len(blob))
print()

# --- the guard decision, reproduced exactly as find-waiter-probe2.py had it ---
head = blob[:8192]
nul_in_head = b"\x00" in head
print("=== the guard as written in find-waiter-probe2.py ===")
print("  b'\\x00' in blob[:8192] : %s" % nul_in_head)
print("  => sweep would %s this file" % ("SKIP it as binary" if nul_in_head else "read it"))
print()

if nul_in_head:
    offs = [i for i, b in enumerate(blob) if b == 0]
    print("=== NUL bytes: %d total, first 20 offsets ===" % len(offs))
    print("  %s" % offs[:20])
    print()
    for off in offs[:5]:
        s = max(0, off - 40)
        ctx = blob[s:off + 40]
        print("  offset %d, context bytes %d..%d:" % (off, s, off + 40))
        print("    %r" % ctx)
    print()

print("=== byte classes over the whole file ===")
c = collections.Counter(blob)
print("  total bytes      : %d" % len(blob))
print("  NUL              : %d" % c[0])
print("  ASCII printable  : %d" % sum(v for k, v in c.items() if 32 <= k < 127))
print("  >=0x80 (non-ASCII): %d" % sum(v for k, v in c.items() if k >= 128))
top = c.most_common(12)
print("  top 12 byte values:")
for b, n in top:
    ch = chr(b) if 32 <= b < 127 else ("<NUL>" if b == 0 else "<%02X>" % b)
    print("     0x%02X %-8s x%d" % (b, ch, n))
print()

print("=== verdict ===")
if nul_in_head:
    print("  CONFIRMED: the NUL guard is what hid a source file that is present.")
    print("  The sweep's positive control passed anyway, because the control only")
    print("  proved the guard ACCEPTS one file -- never that it ACCEPTS all of them.")
else:
    print("  REFUTED: no NUL in the first 8 KiB, so the guard is not the cause.")
    print("  Something else skipped the file; the sweep logic must be re-read.")
