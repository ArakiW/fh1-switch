import os, re, sys

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'
PATTERNS = sys.argv[1:]

files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp') and 'recomp' in f])
pats = [(p, re.compile(p)) for p in PATTERNS]

for fn in files:
    with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
        cur = None
        for i, ln in enumerate(f, 1):
            m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', ln)
            if m:
                cur = m.group(1)
            for label, p in pats:
                if p.search(ln):
                    print('%s:%d [%s] %s' % (fn, i, cur, ln.strip()[:220]))