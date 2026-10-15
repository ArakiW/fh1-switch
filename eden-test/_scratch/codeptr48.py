import os, re

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw48-20261007-210956"
p = os.path.join(RUN, "fh1_hostptr_scan.log")
lines = open(p, "r", encoding="utf-8", errors="replace").read().split("\n")

hits = []
for L in lines:
    m = re.search(r'CODE-PTR seq=(\d+) target=([0-9A-F]+) found_at=([0-9A-F]+)', L)
    if m:
        hits.append((int(m.group(1)), int(m.group(2), 16), int(m.group(3), 16)))
print("CODE-PTR hits parsed:", len(hits))

TARGETS = {
    0x82A74820: "sub_82A74820  job-queue producer  (0 entries, never called)",
    0x82A746F8: "sub_82A746F8  drainer thread entry (entries=1)",
    0x82A7A280: "sub_82A7A280  other frozen thread (entries=1)",
    0x82A73840: "sub_82A73840  2nd KeSetEvent caller",
    0x82A75328: "sub_82A75328  POSITIVE CONTROL (5 call sites)",
    0x82A7E930: "sub_82A7E930  previously reported FOUND x22 in .data",
}
print()
print("=== do any CODE-PTR table entries point at the job-queue functions? ===")
for addr, desc in TARGETS.items():
    m = [h for h in hits if h[1] == addr]
    if m:
        for seq, tgt, at in m:
            print("  FOUND  %08X  seq=%d found_at=%08X   %s" % (addr, seq, at, desc))
    else:
        print("  absent %08X                              %s" % (addr, desc))

print()
print("=== distribution of the 75 CODE-PTR targets ===")
import collections
buckets = collections.Counter(t >> 20 for _, t, _ in hits)
for k in sorted(buckets):
    print("   0x%02Xxxxxxx : %d" % (k, buckets[k]))
print()
print("=== are any found_at addresses inside the CODE region (>=0x823E0000)? ===")
incode = [(s, t, a) for s, t, a in hits if a >= 0x823E0000]
print("   %d of %d" % (len(incode), len(hits)))
for s, t, a in incode[:15]:
    print("      seq=%d target=%08X found_at=%08X" % (s, t, a))