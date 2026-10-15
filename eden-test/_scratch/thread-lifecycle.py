import os, re, collections

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/watch54-20261008-002201"

# --- threads that actually appeared in a dump (dedup by handle) ---
seen = {}
cr = open(os.path.join(RUN, "fh1_crash.log"), "r", encoding="utf-8", errors="replace").read().split("\n")
for L in cr:
    m = re.search(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)", L)
    if m:
        seen.setdefault(m.group(1), (m.group(2), m.group(3)))

# --- Thread handles from the census: only ALLOC lines, deduped by handle ---
alloc = {}
order = []
for L in open(os.path.join(RUN, "fh1_handle_census.log"), "r", encoding="utf-8", errors="replace"):
    if not L.startswith("ALLOC"):
        continue                      # NEIGHBOR lines repeat every report -- ignore them
    m = re.search(r"ALLOC seq=(\d+) handle=(F8[0-9A-F]+)\s+slot=(\d+)\s+kind=(\w+)", L)
    if not m:
        continue
    seq, h, slot, kind = int(m.group(1)), m.group(2), int(m.group(3)), m.group(4)
    if kind == "Thread" and h not in alloc:
        alloc[h] = (seq, slot)
        order.append(h)

print("Thread handles ALLOCated (deduped): %d" % len(alloc))
print("Thread handles seen in dumps      : %d" % len(seen))
print()
print("%-10s %6s %6s  %-10s %s" % ("handle", "seq", "slot", "seen?", "last lr / guest"))
missing = []
for h in order:
    seq, slot = alloc[h]
    s = seen.get(h)
    mark = "yes" if s else "** NO **"
    if not s:
        missing.append((seq, h, slot))
    print("%-10s %6d %6d  %-10s %s" % (h, seq, slot, mark,
          ("guest=%s lr=%s" % s) if s else ""))

print()
print("=== ALLOCATED BUT NEVER OBSERVED: %d ===" % len(missing))
for seq, h, slot in missing:
    print("   %s  seq=%d slot=%d" % (h, seq, slot))
if not missing:
    print("   (none -- every allocated thread was observed at least once)")

# where does the main thread's wait sit in that alloc order?
main = alloc.get("F8000014", (None, None))
print()
print("main thread F8000014 was alloc seq=%s slot=%s" % main)
print("threads allocated AFTER the main thread's object was created: %d" %
      len([h for h in order if alloc[h][0] > (main[0] or 0)]))