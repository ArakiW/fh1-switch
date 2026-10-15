import os, re, sys, collections

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/exact49-20261007-214707"
cr = open(os.path.join(RUN, "fh1_crash.log"), "r", encoding="utf-8", errors="replace").read().split("\n")
print("lines:", len(cr))

# Blocks look like:  THREADS (heartbeat): / '' F-handle=.. / STACK <h> sp=..: [x]=y ...
blocks = []
i = 0
cur_handle = None
while i < len(cr):
    L = cr[i]
    m = re.search(r"F-handle=([0-9A-F]+)\s+guest=([0-9A-F]+)\s+run\s+lr=([0-9A-F]+)\s+r30=([0-9A-F]+)\s+r31=([0-9A-F]+)", L)
    if m:
        cur_handle = m.group(1)
        frames = []
        j = i + 1
        while j < len(cr) and not re.search(r"F-handle=|STUCK-STRUCT|THREADS \(heartbeat\)", cr[j]):
            f = re.search(r'\[([0-9A-F]+)\]=([0-9A-F]+)', cr[j])
            if f:
                frames.append((int(f.group(1), 16), int(f.group(2), 16)))
            j += 1
        blocks.append((i + 1, cur_handle, m.group(2), m.group(3), m.group(4), m.group(5), frames))
        i = j
    else:
        i += 1

print("heartbeat blocks:", len(blocks))
byh = collections.defaultdict(list)
for b in blocks:
    byh[b[1]].append(b)

for h, bs in sorted(byh.items()):
    print("\n=== handle %s : %d heartbeats ===" % (h, len(bs)))
    # only the parked ones
    parked = [b for b in bs if b[3] == "82465EF8"]
    print("   parked at 82465EF8: %d / %d" % (len(parked), len(bs)))
    if not parked:
        continue
    b = parked[-1]
    print("   line %d  lr=%s r30=%s r31=%s  frames=%d" % (b[0], b[3], b[4], b[5], len(b[6])))
    print("   --- stack (most recent first) ---")
    for idx, (sp, v) in enumerate(b[6]):
        print("     %2d  [%08X] = %08X" % (idx, sp, v))
    # stack signature: how many distinct stacks across all parked heartbeats
    sigs = collections.Counter(tuple(v for _, v in bb[6]) for bb in parked)
    print("   distinct stack signatures while parked: %d" % len(sigs))
    for sig, n in sigs.most_common(3):
        print("     x%-3d %s" % (n, " ".join("%08X" % v for v in sig)))
    break