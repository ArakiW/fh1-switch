import sys, os, re

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'

def enclosing(fn, lineno):
    p = os.path.join(BASE, fn)
    with open(p, 'r', encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    pat = re.compile(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)')
    best = None
    for i in range(lineno - 1, -1, -1):
        m = pat.search(lines[i])
        if m:
            best = (i + 1, m.group(1), lines[i].strip())
            break
    print('%s:%d -> enclosing DEFINE_REX_FUNC at line %d : %s   [%s]' % (fn, lineno, best[0] if best else -1, best[1] if best else 'NONE', best[2] if best else ''))
    # also print any closing brace / end estimate: next DEFINE_REX_FUNC after
    nxt = None
    for i in range(lineno, len(lines)):
        m = pat.search(lines[i])
        if m:
            nxt = (i + 1, m.group(1))
            break
    print('   next DEFINE_REX_FUNC at line %d : %s' % (nxt[0] if nxt else -1, nxt[1] if nxt else 'NONE'))

for arg in sys.argv[1:]:
    fn, ln = arg.rsplit(':', 1)
    enclosing(fn, int(ln))