"""Dump the raw bytes of the created_by lines.

Why: the census printed `created_by= G` where a `sub_...` function name was
expected. Before spending a 25-minute rebuild on a theory, look at the actual
bytes -- a truncated string, an embedded control character and a genuinely bad
pointer all print as "something short" and must not be confused.

Also prints every distinct creator value seen, so a run where the accessor worked
for some handles and not others is visible instead of averaged away.
"""
import os
import re
import sys
import glob

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"

tags = sys.argv[1:] or [os.path.basename(os.path.dirname(p))
                        for p in sorted(glob.glob(os.path.join(RUNS, "fnw60-*", "fh1_handle_census.log")))]

pat = re.compile(r"created_by=(.*?) ->")

for tag in tags:
    p = os.path.join(RUNS, tag, "fh1_handle_census.log")
    if not os.path.exists(p):
        continue
    data = open(p, "rb").read()
    print("=" * 78)
    print(tag, " bytes=%d" % len(data))
    seen = {}
    for m in re.finditer(rb"ALLOC seq=(\d+) handle=(\w+).*? kind=(\w+)\(\d+\).*? by=([^\n]*?) lines=",
                         data):
        seq, h, kind, by = m.group(1).decode(), m.group(2).decode(), m.group(3).decode(), m.group(4)
        seen.setdefault(by, []).append("%s/%s" % (h, kind))
    print("  distinct 'by=' values (raw bytes, hex):")
    for by, who in sorted(seen.items(), key=lambda kv: -len(kv[1])):
        print("    %-28r hex=%-18s count=%-5d e.g. %s"
              % (by, by.hex() or "(empty)", len(who), ", ".join(who[:3])))
    # raw hexdump of the first two by= fields, byte for byte
    for m in list(re.finditer(rb"by=([^\n]{0,24}) lines=", data))[:2]:
        s = m.group(1)
        print("  raw: %r" % s)
        print("       %s" % " ".join("%02x" % b for b in s[:16]))
    # any created_by lines
    cm = re.search(rb"PROBE (\w+)[^\n]*created_by=([^\n]*?) ->", data)
    if cm:
        print("  PROBE %s created_by=%r hex=%s"
              % (cm.group(1).decode(), cm.group(2), cm.group(2).hex()))
