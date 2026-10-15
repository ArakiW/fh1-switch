import os, re, io, collections, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
dirs = [d for d in os.listdir(RUNS) if d.startswith("long53")]
dirs.sort()
if not dirs:
    print("no long53 run found"); raise SystemExit
RUN = os.path.join(RUNS, dirs[-1])
print("run:", RUN)

REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
byaddr = {}
rows = []
with io.open(REG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = SETFN.search(line)
        if m:
            a, n = int(m.group(1), 16), m.group(2)
            rows.append((a, n)); byaddr.setdefault(a, n)
rows.sort()

def resolve(a):
    if a in byaddr:
        return byaddr[a]
    lo = None
    for x, n in rows:
        if x <= a: lo = (x, n)
        else: break
    return (lo[1] + "+0x%X" % (a - lo[0])) if lo else "???"

cr = open(os.path.join(RUN, "fh1_crash.log"), "r", encoding="utf-8", errors="replace").read().split("\n")
TH = re.compile(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)")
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
    blocks.append((m.groups(), fr))
    i = j

byh = collections.defaultdict(list)
for g, fr in blocks: byh[g[0]].append((g, fr))

print("heartbeats per thread:", {h: len(v) for h, v in sorted(byh.items())})
print()
for h, v in sorted(byh.items()):
    sigs = collections.Counter(tuple(f) for _, f in v)
    lrs = collections.Counter(g[2] for g, _ in v)
    g, fr = v[-1]
    top, cnt = sigs.most_common(1)[0]
    parked = sum(1 for gg, _ in v if gg[2] == "82465EF8")
    print("=== %s : %d heartbeats | parked@82465EF8=%d | distinct stacks=%d (top x%d)" % (h, len(v), parked, len(sigs), cnt))
    print("    distinct lr: %d ; top: %s" % (len(lrs), lrs.most_common(4)))
    print("    LAST: lr=%s r31=%s" % (g[2], g[4]))
    print("    last stack (deep->outer): %s" % " ".join("%08X(%s)" % (a, resolve(a)) for a in fr[:6]))

print()
print("=== graphics bring-up reached? ===")
cp = os.path.join(RUN, "fh1_call_census.log")
if os.path.exists(cp):
    lines = open(cp, "r", encoding="utf-8", errors="replace").read().split("\n")
    idxs = [k for k, L in enumerate(lines) if "FN-WATCH cumulative" in L]
    print("FN-WATCH blocks: %d" % len(idxs))
    if idxs:
        for L in lines[idxs[-1]:idxs[-1]+70]:
            m = re.search(r"(sub_[0-9A-F]{8})\s+entries=(\d+)", L)
            if m and m.group(1) in ("sub_829FD808", "sub_829FD1D8", "sub_829EE7B8", "sub_82DCEC28",
                                    "sub_82A81080", "sub_82CFC648", "sub_8240A7E8", "sub_82465EC0"):
                print("   " + m.group(0))
            if "fn_watch_total" in L:
                print("   " + L.strip()); break