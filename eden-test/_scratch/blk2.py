import os, re, sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")
IDX = os.path.join(os.path.dirname(os.path.abspath(__file__)), "rdf_index.json")

LABEL_RE = re.compile(r'^\s*(loc_[0-9A-Fa-f]+):\s*$')
GOTO_RE = re.compile(r'goto (loc_[0-9A-Fa-f]+);')
CALLEE_RE = re.compile(r'^\s*([A-Za-z_][A-Za-z0-9_]*)\(ctx, base\);')
MEMCPY_RE = re.compile(r'\b(memcpy|memmove|memset|bcopy)\s*\(')
BR_CALL_RE = re.compile(r'^\s*// (bl|b|blrl|bctrl) 0x([0-9a-f]+)')
BLOCK_KW = ("Wait", "Sleep", "Yield", "Block", "Suspend", "Acquire",
            "Enter", "Lock", "Semaphore", "Event", "CriticalSection")
KERN = ("Nt", "Ke", "Ob", "Rtl", "Ex", "Xen", "XThread", "XEvent", "XSemaphore")
CTX = 9


def read_full(name, idx, cap=60000):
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
        if len(out) >= cap:
            out.append((i + 2, "   ...HARD TRUNC %d" % cap))
            break
    return mod, fn, start, out


def report(name, idx):
    res = read_full(name, idx)
    if not res:
        print("### %s : NOT FOUND" % name); return
    mod, fn, start, body = res
    closed = body[-1][1].strip().startswith("}")
    print("=" * 78)
    print("### %s  (%s/%s L%d..%d, %d lines)  reached_closing_brace=%s"
          % (name, mod, fn, body[0][0], body[-1][0], len(body), closed))
    print("  LAST 6 LINES:")
    for a, b in body[-6:]:
        print("   %6d| %s" % (a, b.rstrip()[:150]))

    labelset = {}
    for ln, L in body:
        m = LABEL_RE.match(L)
        if m and m.group(1) not in labelset:
            labelset[m.group(1)] = ln

    backs = []
    for i, (ln, L) in enumerate(body):
        g = GOTO_RE.search(L)
        if g:
            tgt = g.group(1)
            tl = labelset.get(tgt)
            if tl is not None and tl < ln:
                backs.append((ln, tgt, tl, i))
    print("-- BACK-EDGES (line-order): %d" % len(backs))
    for k, (ln, tgt, tl, i) in enumerate(backs, 1):
        print("  [BE%d] L%d -> %s (label at L%d) | %s" % (k, ln, tgt, tl, body[i][1].strip()[:120]))
        for a, b in body[max(0, i - CTX): i + CTX + 1]:
            print("     %6d| %s" % (a, b.rstrip()[:150]))
        print()

    print("-- KEYWORD-BLOCK / KERN-PREFIX / IMPORT call sites:")
    hits = 0
    for i, (ln, L) in enumerate(body):
        c = CALLEE_RE.match(L)
        if not c:
            continue
        callee = c.group(1)
        flag = None
        if callee.startswith("__imp"):
            flag = "IMPORT"
        elif any(k in callee for k in BLOCK_KW):
            flag = "KEYWORD-BLOCK"
        elif any(callee.startswith(k) for k in KERN):
            flag = "KERN-PREFIX"
        if flag:
            hits += 1
            print("  L%-6d [%s] %s" % (ln, flag, callee))
            for a, b in body[max(0, i - 5): i + 1]:
                print("     %6d| %s" % (a, b.rstrip()[:150]))
            print()
    if not hits:
        print("  (none)\n")

    print("-- memcpy/memset-family sites:")
    n = 0
    for i, (ln, L) in enumerate(body):
        if MEMCPY_RE.search(L):
            n += 1
            print("  L%-6d %s" % (ln, L.strip()[:150]))
            for a, b in body[max(0, i - 7): i + 2]:
                print("     %6d| %s" % (a, b.rstrip()[:150]))
            print()
    if not n:
        print("  (none)\n")

    print("-- ALL DIRECT CALLEES (%d):" % sum(1 for ln, L in body if CALLEE_RE.match(L)))
    pend = None
    cur = "entry"
    allc = []
    for ln, L in body:
        m = LABEL_RE.match(L)
        if m:
            cur = m.group(1)
        cm = BR_CALL_RE.match(L)
        if cm:
            pend = cur
            continue
        c = CALLEE_RE.match(L)
        if c and pend and c.group(1) != "REX_FUNC_PROLOGUE":
            allc.append((ln, pend, c.group(1)))
            pend = None
    for ln, lab, callee in allc:
        print("   L%-6d %-16s -> %s" % (ln, lab, callee))
    print()


if __name__ == "__main__":
    import json
    idx = json.load(open(IDX, "r", encoding="utf-8"))
    for n in sys.argv[1:]:
        report(n, idx)
