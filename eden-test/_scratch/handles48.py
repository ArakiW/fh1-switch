import os, re, collections

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw48-20261007-210956"
p = os.path.join(RUN, "fh1_handle_census.log")
lines = open(p, "r", encoding="utf-8", errors="replace").read().split("\n")

TARGET = ["F80003C4", "F8000370", "F8000404", "F80003FC", "F80003E4", "F8000014"]

alloc = {}
released = set()
kinds = collections.Counter()
for i, L in enumerate(lines):
    m = re.search(r'\bALLOC\b.*?handle=(F8[0-9A-F]+)\s+slot=(\d+)\s+kind=(\w+)\((\d+)\)\s+host=([0-9A-F]+)', L)
    if m:
        alloc[m.group(1)] = (i + 1, m.group(2), m.group(3), int(m.group(4)), m.group(5))
        kinds[m.group(3)] += 1
        continue
    m = re.search(r'\bRELEASE\b.*?handle=(F8[0-9A-F]+)', L)
    if m:
        released.add(m.group(1))

print("ALLOC events: %d   RELEASE events: %d   distinct handles: %d"
      % (len(alloc), len(released), len(alloc)))
print("kinds:", dict(kinds))
print()
print("=== the handles the parked threads are waiting on ===")
for h in TARGET:
    if h in alloc:
        ln, slot, kind, code, host = alloc[h]
        print("  %s  line%-6d slot=%-6s kind=%s(%d) host=%s   RELEASED=%s"
              % (h, ln, slot, kind, code, host, h in released))
    else:
        print("  %s  -- NOT in ALLOC log" % h)
print()
print("=== threads created (kind=Thread) ===")
for h, (ln, slot, kind, code, host) in sorted(alloc.items()):
    if kind == "Thread":
        print("  %s line%-6d slot=%-6s host=%s  RELEASED=%s" % (h, ln, slot, host, h in released))
print()
print("=== events (kind=Event) count and any released ===")
ev = [h for h, v in alloc.items() if v[2] == "Event"]
print("  Event handles: %d ; released: %d" % (len(ev), len([h for h in ev if h in released])))
print()
print("=== last 25 census lines ===")
for L in [x for x in lines if x.strip()][-25:]:
    print("  " + L[:150])