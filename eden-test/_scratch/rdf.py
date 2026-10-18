import os, re, sys, json

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")
IDX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "rdf_index.json")

DEF_RE = re.compile(r'DEFINE_REX_FUNC\(([A-Za-z0-9_]+)\)')
SET_RE = re.compile(r'SetFunction\(\s*(0[xX][0-9A-Fa-f]+)\s*,\s*([A-Za-z0-9_]+)\s*\)')


def files():
    out = []
    for mod in MODS:
        d = os.path.join(GEN, mod)
        for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
            if fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp"):
                out.append((mod, fn, os.path.join(d, fn)))
    return out


def build():
    idx = {}
    for mod, fn, p in files():
        with open(p, "r", encoding="latin-1") as fh:
            data = fh.read()
        for m in DEF_RE.finditer(data):
            idx[m.group(1)] = (mod, fn, data.count("\n", 0, m.start()) + 1)
    return idx


def load():
    if os.path.exists(IDX):
        with open(IDX, "r", encoding="utf-8") as fh:
            d = json.load(fh)
        if d.get("_files") == len(files()):
            return d
    idx = build()
    idx["_files"] = len(files())
    with open(IDX, "w", encoding="utf-8") as fh:
        json.dump(idx, fh)
    return idx


def body(p, start, span):
    with open(p, "r", encoding="latin-1") as fh:
        lines = fh.read().split("\n")
    out = []
    depth, began = 0, False
    for i in range(start - 1, len(lines)):
        L = lines[i]
        out.append("%6d| %s" % (i + 1, L.rstrip()[:150]))
        for ch in L:
            if ch == "{":
                depth += 1; began = True
            elif ch == "}":
                depth -= 1
        if began and depth <= 0:
            return out, False
        if span and len(out) >= span:
            out.append("      *** TRUNCATED at span=%d -- THIS IS NOT THE WHOLE FUNCTION ***"
                       % span)
            return out, True
    return out, False


def main():
    args = sys.argv[1:]
    # span 0 == no cap.  The 400-line default silently truncated the biggest
    # functions in the tree (sub_824843E8 is 6357 lines) and printed a plausible
    # looking partial body; a reader who trusted it drew conclusions from 6% of
    # the code.  Default is now unlimited, and any cap prints LOUD.
    span = 0
    if args and args[0].startswith("--span="):
        span = int(args[0].split("=")[1]); args = args[1:]
    idx = load()
    for name in args:
        print("=" * 78)
        rec = idx.get(name)
        if not rec:
            print("%s : NOT FOUND" % name); print(); continue
        mod, fn, start = rec
        out, trunc = body(os.path.join(GEN, mod, fn), start, span)
        print("%s  @  %s/%s line %d   (full=%s)" % (name, mod, fn, start, "NO" if trunc else "YES"))
        for L in out:
            print(L)
        print()


main()
