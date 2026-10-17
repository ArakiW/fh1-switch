import os, re, collections

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
TH = re.compile(r"F-handle=([0-9A-F]+).*?lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)\s+disp=([0-9A-F]+)\s+indir=([0-9A-F]+)")

print("=== sub_8255AE10 区间 (0x8255AE10 .. 0x8255AE80) 内的线程采样 ===")
for d in sorted(os.listdir(RUNS)):
    c = os.path.join(RUNS, d, "fh1_crash.log")
    if not os.path.exists(c):
        continue
    hits = []
    with open(c, "r", encoding="utf-8", errors="replace") as f:
        for i, L in enumerate(f, 1):
            m = TH.search(L)
            if not m:
                continue
            disp = int(m.group(5), 16)
            if 0x8255AE10 <= disp <= 0x8255AE80:
                hits.append((i, m.group(1), m.group(2), m.group(3), m.group(4), m.group(5), m.group(6)))
    if hits:
        print("\n  %s : %d sample(s)" % (d, len(hits)))
        for h in hits[:20]:
            print("     line %-6d handle=%s lr=%s r30=%s r31=%s disp=%s indir=%s" % h)

print()
print("=== 每个 run 里出现过哪些 disp（按 run）===")
for d in sorted(os.listdir(RUNS)):
    c = os.path.join(RUNS, d, "fh1_crash.log")
    if not os.path.exists(c):
        continue
    cnt = collections.Counter()
    handles = collections.Counter()
    with open(c, "r", encoding="utf-8", errors="replace") as f:
        for L in f:
            m = TH.search(L)
            if m:
                cnt[m.group(5)] += 1
                handles[m.group(1)] += 1
    if cnt:
        print("  %-28d %s" % (len(cnt), " ".join("%s:%d" % (k, v) for k, v in cnt.most_common(6))))