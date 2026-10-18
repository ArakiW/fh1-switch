import os, re, sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from calls import load_index, read_body, BLOCK_KW, KERN

LABEL_RE = re.compile(r'^\s*(loc_[0-9A-Fa-f]+):\s*$')
GOTO_RE = re.compile(r'goto (loc_[0-9A-Fa-f]+);')
CALLEE_RE = re.compile(r'^\s*([A-Za-z_][A-Za-z0-9_]*)\(ctx, base\);')
MEMCPY_RE = re.compile(r'\b(memcpy|memmove|memset)\b')
CTX = 8


def report(name, idx):
    res = read_body(name, idx)
    if not res:
        print("### %s : NOT FOUND" % name)
        return
    mod, fn, start, body = res
    print("=" * 78)
    print("### %s  (%s/%s L%d..%d, %d lines)" % (name, mod, fn, body[0][0], body[-1][0], len(body)))
    last = body[-1][1]
    print("ends-with: %s   | closed_with_brace=%s" % (last.strip()[:80], last.strip().startswith("}")))
    lines = [(ln, L.rstrip()[:150]) for ln, L in body]

    labelset = {}
    for i, (ln, L) in enumerate(body):
        m = LABEL_RE.match(L)
        if m and m.group(1) not in labelset:
            labelset[m.group(1)] = ln

    # ---- back edges ----
    backs = []
    for i, (ln, L) in enumerate(body):
        g = GOTO_RE.search(L)
        if g:
            tgt = g.group(1)
            tl = labelset.get(tgt)
            if tl is not None and tl < ln:
                backs.append((ln, tgt, tl, i))
    print("-- BACK-EDGES: %d" % len(backs))
    for k, (ln, tgt, tl, i) in enumerate(backs, 1):
        print("  [BE%d] L%d -> %s (label defined at L%d)   | %s" % (k, ln, tgt, tl, L2(body, i)))
        print("      context L%d..L%d:" % (max(body[0][0], ln - CTX), min(body[-1][0], ln + CTX)))
        for a, b in body[max(0, i - CTX): i + CTX + 1]:
            print("   %6d| %s" % (a, b.rstrip()[:150]))
        print()

    # ---- keyword-block / kernel calls ----
    print("-- BLOCKING-KEYWORD or KERNEL-PREFIX or IMPORT call sites:")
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
            print("  L%-6d [%s] %s   | %s" % (ln, flag, callee, L.strip()))
            for a, b in body[max(0, i - 4): i + 2]:
                print("     %6d| %s" % (a, b.rstrip()[:150]))
            print()
    if not hits:
        print("  (none)\n")

    # ---- tail calls ----
    print("-- TAIL CALLS:")
    n = 0
    for i, (ln, L) in enumerate(body):
        if "REX_TAIL_CALL" in L:
            n += 1
            print("  L%-6d %s" % (ln, L.strip()[:150]))
    if not n:
        print("  (none)")
    print()


def L2(body, i):
    return body[i][1].strip()[:150]


if __name__ == "__main__":
    idx = load_index()
    for n in sys.argv[1:]:
        report(n, idx)
