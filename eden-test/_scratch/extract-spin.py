import os, re, sys

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
OUT  = r"E:/AI/FH1_SWITCH/eden-test/_scratch/spinbody"

os.makedirs(OUT, exist_ok=True)

def load(fn):
    with open(os.path.join(ROOT, fn), "rb") as fh:
        return fh.read().decode("latin-1")

def extract_def(data, name, maxlines=600):
    """Return the body of DEFINE_REX_FUNC(name) { ... } starting at that line."""
    lines = data.split("\n")
    start = None
    for i, L in enumerate(lines):
        if "DEFINE_REX_FUNC(%s)" % name in L:
            start = i
            break
    if start is None:
        return None, None
    # brace-count from the start line
    depth = 0
    started = False
    out = []
    for i in range(start, min(len(lines), start + maxlines * 4)):
        L = lines[i]
        out.append("%d\t%s" % (i + 1, L))
        for ch in L:
            if ch == "{":
                depth += 1
                started = True
            elif ch == "}":
                depth -= 1
        if started and depth <= 0:
            return out, start + 1
    return out, start + 1

def find_def_file(name):
    fnpat = re.compile(r'DEFINE_REX_FUNC\(%s\)' % name)
    for fn in sorted(os.listdir(ROOT)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        p = os.path.join(ROOT, fn)
        with open(p, "rb") as fh:
            data = fh.read()
        if fnpat.search(data.decode("latin-1")):
            return fn
    return None

def dump_range(fn, lo, hi, tag):
    lines = load(fn).split("\n")
    body = ["%d\t%s" % (n, lines[n-1]) for n in range(lo, min(hi, len(lines)) + 1)]
    p = os.path.join(OUT, "%s__%s__L%d-%d.txt" % (tag, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", ""), lo, hi))
    with open(p, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("\n".join(body) + "\n")
    return p

TARGETS = ["sub_82A81080", "sub_82A810A0", "sub_82A83318", "sub_82CFC648"]
report = {}
for t in TARGETS:
    fn = find_def_file(t)
    if not fn:
        report[t] = "DEF NOT FOUND"
        continue
    data = load(fn)
    body, startline = extract_def(data, t)
    p = os.path.join(OUT, "%s__%s__body.txt" % (t, fn.replace("pinyon_shift_recomp.", "r").replace(".cpp", "")))
    with open(p, "w", encoding="utf-8", newline="\n") as fh:
        fh.write("FILE %s START %d\n" % (fn, startline))
        fh.write("\n".join(body) + "\n")
    report[t] = "%s startline=%d nlines=%d -> %s" % (fn, startline, len(body), p)
    print("%-16s %s  (body %d lines)" % (t, report[t], len(body)))

# caller context: recomp.123.cpp around 27150-27230
c = dump_range("pinyon_shift_recomp.123.cpp", 27140, 27240, "CALLER")
print("\ncaller context ->", c)