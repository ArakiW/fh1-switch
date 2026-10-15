import os, re, collections

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
DEF = re.compile(rb'DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]{8})\)')
CALL = re.compile(rb'(sub_82cfc648)\s*\(')   # lowercase: matched against `low`

hits = collections.Counter()
callers_with_lines = collections.defaultdict(list)
scanned = 0

for fn in sorted(os.listdir(ROOT)):
    if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
        continue
    path = os.path.join(ROOT, fn)
    with open(path, "rb") as fh:
        data = fh.read()
    scanned += 1
    low = data.lower()
    positions = [m.start() for m in CALL.finditer(low)]
    if not positions:
        continue
    # build a sorted list of (line, name) for every DEFINE_REX_FUNC in this file
    defs = []
    for m in DEF.finditer(data):
        defs.append((data.count(b"\n", 0, m.start()) + 1, m.group(1).decode("latin-1")))
    defs.sort()
    for p in positions:
        line = data.count(b"\n", 0, p) + 1
        cur = None
        for dl, dn in defs:
            if dl <= line:
                cur = dn
            else:
                break
        if cur is None:
            cur = "<before-first-DEFINE_REX_FUNC>"
        hits[cur] += 1
        callers_with_lines[cur].append("%s:%d" % (fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), line))

print("scanned %d recomp TUs" % scanned)
print("sub_82CFC648 call sites: %d, in %d distinct caller functions"
      % (sum(hits.values()), len(hits)))
print()
print("top 25 callers:")
for name, n in hits.most_common(25):
    print("  %-16s %3d   %s" % (name, n, " ".join(callers_with_lines[name][:3])))
print()
tail = [(k, v) for k, v in hits.items() if v == 1]
print("callers with exactly 1 call site: %d" % len(tail))
if sum(hits.values()) == 0:
    print("*** ZERO call sites found -- the extractor is broken, not the binary ***")
else:
    print("(so the call sites are spread over many small callers, not one hot dispatcher)")