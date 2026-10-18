import os, re, sys, json

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")
IDX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "rdf_index.json")

BLOCK_KW = ("Wait", "Sleep", "Yield", "Block", "Suspend", "Acquire",
            "Enter", "Lock", "Semaphore", "Event", "WaitFor", "CriticalSection")
KERN = ("Nt", "Ke", "Ob", "Rtl", "Ex", "Xen", "XThread", "XEvent", "XSemaphore")

DEF_RE = re.compile(r'DEFINE_REX_FUNC\(([A-Za-z0-9_]+)\)')


def files():
    out = []
    for mod in MODS:
        d = os.path.join(GEN, mod)
        for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
            if fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp"):
                out.append((mod, fn, os.path.join(d, fn)))
    return out


def build_index():
    idx = {}
    for mod, fn, p in files():
        with open(p, "r", encoding="latin-1") as fh:
            data = fh.read()
        for m in DEF_RE.finditer(data):
            idx[m.group(1)] = (mod, fn, data.count("\n", 0, m.start()) + 1)
    idx["_files"] = len(files())
    return idx


def load_index():
    if os.path.exists(IDX):
        with open(IDX, "r", encoding="utf-8") as fh:
            d = json.load(fh)
        if d.get("_files") == len(files()):
            return d
    idx = build_index()
    with open(IDX, "w", encoding="utf-8") as fh:
        json.dump(idx, fh)
    return idx


def read_body(name, idx):
    rec = idx.get(name)
    if not rec:
        return None
    mod, fn, start = rec
    p = os.path.join(GEN, mod, fn)
    with open(p, "r", encoding="latin-1") as fh:
        lines = fh.read().split("\n")
    out, depth, began = [], 0, False
    for i in range(start - 1, len(lines)):
        L = lines[i]
        out.append((i + 1, L))
        for ch in L:
            if ch == "{":
                depth += 1; began = True
            elif ch == "}":
                depth -= 1
        if began and depth <= 0:
            break
        if len(out) >= 200000:
            out.append((i + 2, "   ...HARD TRUNC 200000"))
            out.append((i + 3, "   ...TRUNCATED=TRUE  THIS IS NOT THE WHOLE FUNCTION"))
            break
    return mod, fn, start, out


LABEL_RE = re.compile(r'^\s*(loc_[0-9A-Fa-f]+):\s*$')
BR_CALL_RE = re.compile(r'^\s*// (bl|b|blrl|bctrl) 0x([0-9a-f]+)')
GOTO_RE = re.compile(r'goto (loc_[0-9A-Fa-f]+);')
CALLEE_RE = re.compile(r'^\s*([A-Za-z_][A-Za-z0-9_]*)\(ctx, base\);')
TAIL_RE = re.compile(r'REX_TAIL_CALL\(([^)]*)\)')
IMP_RE = re.compile(r'^\s*(__imp__[A-Za-z0-9_]+|__imp_[A-Za-z0-9_]+)\(ctx, base\);')
ADDR_COMMENT_RE = re.compile(r'^\s*// ([a-z0-9.]+)[^0-9]*0x([0-9a-f]+)')


def summarize(name, idx):
    res = read_body(name, idx)
    if not res:
        return "%s : NOT FOUND" % name
    mod, fn, start, body = res
    nlines = len(body)
    labels = []
    for ln, L in body:
        m = LABEL_RE.match(L)
        if m:
            labels.append((ln, m.group(1)))
    labelset = {}
    for ln, lab in labels:
        labelset.setdefault(lab, ln)

    calls, imps, tails, backedges, branches = [], [], [], [], []
    cur_label = "entry"
    pend = None
    for ln, L in body:
        m = LABEL_RE.match(L)
        if m:
            cur_label = m.group(1)
        cm = BR_CALL_RE.match(L)
        if cm:
            pend = (cm.group(2), cur_label, ln)
            continue
        g = GOTO_RE.search(L)
        if g:
            tgt = g.group(1)
            kind = "back-edge" if labelset.get(tgt, 10**9) < ln else "forward"
            backedges.append((ln, tgt, kind, L.strip()))
        t = TAIL_RE.search(L)
        if t:
            tails.append((ln, t.group(1), L.strip()))
        i = IMP_RE.match(L)
        if i:
            imps.append((ln, i.group(1), cur_label))
        c = CALLEE_RE.match(L)
        if c and pend and c.group(1) != "REX_FUNC_PROLOGUE":
            calls.append((ln, pend[1], c.group(1), pend[0]))
            pend = None
        a = ADDR_COMMENT_RE.match(L)
        if a and a.group(1) in ("b", "beq", "bne", "blt", "bgt", "ble", "bge",
                                 "bdnz", "bdnzt", "bso", "bns", "bc", "bclr", "blr"):
            branches.append((ln, a.group(1), "0x" + a.group(2)))

    out = []
    # The header used to report `body[-1]` as the last line and `len(body)` as the
    # length, which was honest only while nothing truncated. At the old 2000-line
    # cap, sub_824843E8 (really 6357 lines) printed as "L1146..L3147, 2001 lines" --
    # indistinguishable from a complete read, and its BE4 spin at L7299 (invisible
    # below the cap) was missed entirely. Truncation is now a field in the header,
    # so a capped read can never be quoted as a whole function.
    truncated = any("TRUNCATED=TRUE" in L for _, L in body)
    out.append("### %s   (%s/%s L%d..%d, %d lines%s)" % (
        name, mod, fn, body[0][0], body[-1][0], len(body),
        "  *** TRUNCATED -- NOT A COMPLETE FUNCTION ***" if truncated else ""))
    out.append("labels: " + ", ".join(l for _, l in labels))
    out.append("-- calls (%d):" % len(calls))
    for ln, lab, callee, addr in calls:
        flag = ""
        if callee.startswith("__imp"):
            flag = "  [IMPORT]"
        elif any(k in callee for k in BLOCK_KW):
            flag = "  [KEYWORD-BLOCK]"
        elif any(callee.startswith(k) or callee.startswith("sub_" + k) for k in KERN):
            flag = "  [KERN-PREFIX]"
        out.append("   L%-6d %-14s -> %-34s (bl 0x%s)%s" % (ln, lab, callee, addr, flag))
    if imps:
        out.append("-- imports:")
        for ln, nm, lab in imps:
            out.append("   L%-6d %-14s -> %s" % (ln, lab, nm))
    if tails:
        out.append("-- tail calls:")
        for ln, t, raw in tails:
            out.append("   L%-6d %s   | %s" % (ln, t, raw))
    out.append("-- gotos (%d), back-edges (%d):" % (len(backedges), sum(1 for b in backedges if b[2] == "back-edge")))
    for ln, tgt, kind, raw in backedges:
        out.append("   L%-6d %-10s %-14s | %s" % (ln, kind, tgt, raw))
    return "\n".join(out)


if __name__ == "__main__":
    idx = load_index()
    for n in sys.argv[1:]:
        print(summarize(n, idx))
        print()
