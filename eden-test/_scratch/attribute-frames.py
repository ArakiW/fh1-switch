import os, re, collections

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
cr = open(os.path.join(RUNS, "long53-20261007-234034", "fh1_crash.log"),
          "r", encoding="utf-8", errors="replace").read().split("\n")

TH = re.compile(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)")
ZEROED = {0x82C06AD8, 0x82CFCED0, 0x8240AC00}
WANT   = {0x82C06AD8, 0x82CFCED0, 0x8240AC00, 0x82CFCCA8, 0x8240A848, 0x824E6E48,
          0x82449608, 0x8240A938, 0x82C07068, 0x82C010A0, 0x82A7C890, 0x82A7D410}

i, blocks = 0, []
while i < len(cr):
    m = TH.search(cr[i])
    if not m:
        i += 1; continue
    fr = []
    j = i + 1
    while j < len(cr) and not TH.search(cr[j]) and "THREADS (heartbeat)" not in cr[j] and "STUCK-STRUCT" not in cr[j]:
        f2 = re.search(r'\[([0-9A-F]+)\]=([0-9A-F]+)', cr[j])
        if f2: fr.append(int(f2.group(2), 16))
        j += 1
    blocks.append((m.group(1), m.group(3), fr))
    i = j

# which THREAD ever shows each address ON ITS STACK, and how often
owner = collections.defaultdict(collections.Counter)
lrcount = collections.defaultdict(collections.Counter)
for h, lr, fr in blocks:
    lrcount[h][lr] += 1
    for a in fr:
        if a in WANT:
            owner[h][("%08X" % a)] += 1

print("=== which thread ever has each address on its stack (long53) ===")
print("%-10s %s" % ("addr", "  ".join("%-10s" % h for h in sorted(owner))))
for a in sorted(WANT):
    print("%-10s %s" % (a, "  ".join("%-10d" % owner[h].get(a, 0) for h in sorted(owner))))

print("\n=== per-thread lr histogram (top 5 each) ===")
for h in sorted(lrcount):
    print("  %s: %s" % (h, lrcount[h].most_common(5)))

print("\n=== the three that FN-WATCH reported 0 in watch54 ===")
for a in sorted(ZEROED):
    hs = [h for h in owner if owner[h].get("%08X" % a, 0) > 0]
    print("  %s : appears on stacks of %s" % (a, hs if hs else "NOBODY"))