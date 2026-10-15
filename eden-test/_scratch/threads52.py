import os, re, io, collections

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/hang52-20261007-233750"
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"

SETFN = re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
rows = []
with io.open(REG, "r", encoding="utf-8", errors="replace") as f:
    for line in f:
        m = SETFN.search(line)
        if m:
            rows.append((int(m.group(1), 16), m.group(2)))
rows.sort()
byaddr = {}
for a, n in rows:
    byaddr.setdefault(a, n)

def resolve(a):
    if a in byaddr:
        return byaddr[a], "EXACT"
    lo = None
    for x, n in rows:
        if x <= a:
            lo = (x, n)
        else:
            break
    return ((lo[1] + "+0x%X" % (a - lo[0])) if lo else "???", "inside")

cr = open(os.path.join(RUN, "fh1_crash.log"), "r", encoding="utf-8", errors="replace").read().split("\n")

TH = re.compile(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)")
i = 0
blocks = []
while i < len(cr):
    m = TH.search(cr[i])
    if not m:
        i += 1
        continue
    frames = []
    j = i + 1
    while j < len(cr) and not TH.search(cr[j]) and "THREADS (heartbeat)" not in cr[j] and "STUCK-STRUCT" not in cr[j]:
        f2 = re.search(r'\[([0-9A-F]+)\]=([0-9A-F]+)', cr[j])
        if f2:
            frames.append((int(f2.group(1), 16), int(f2.group(2), 16)))
        j += 1
    blocks.append((m.groups(), frames))
    i = j

byh = collections.defaultdict(list)
for g, fr in blocks:
    byh[g[0]].append((g, fr))

print("heartbeats per thread:", {h: len(v) for h, v in sorted(byh.items())})
print()
for h, v in sorted(byh.items()):
    g, fr = v[-1]
    print("=== thread %s : %d heartbeats, last lr=%s r31=%s ===" % (h, len(v), g[2], g[4]))
    # distinct stack signatures
    sigs = collections.Counter(tuple(x for _, x in f) for _, f in v)
    top, cnt = sigs.most_common(1)[0]
    print("    distinct stack signatures: %d ; dominant x%d" % (len(sigs), cnt))
    # lowest sp = deepest
    ordered = sorted(fr)
    for sp, va in ordered:
        nm, kind = resolve(va)
        mark = ""
        print("      [%08X] = %08X  %-6s %s" % (sp, va, kind, nm))
    print()