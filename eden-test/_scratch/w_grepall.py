import os, re, sys

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'
NAMES = sys.argv[1:]

files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp')])
results = {n: [] for n in NAMES}

for fn in files:
    p = os.path.join(BASE, fn)
    try:
        with open(p, 'r', encoding='utf-8', errors='replace') as f:
            for lineno, line in enumerate(f, 1):
                for n in NAMES:
                    if n in line:
                        results[n].append((fn, lineno, line.rstrip()[:400]))
    except Exception as e:
        print('ERR %s: %s' % (fn, e))

for n in NAMES:
    hits = results[n]
    print('=' * 100)
    print('NAME %s -> %d hits' % (n, len(hits)))
    for fn, lineno, t in hits[:80]:
        print('  %s:%d: %s' % (fn, lineno, t))