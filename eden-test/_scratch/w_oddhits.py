import os, re
BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'
files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp')])
strict = re.compile(r'^\s*sub_82CFC648\(ctx, base\);')
for fn in files:
    with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
        for i, ln in enumerate(f, 1):
            if 'sub_82CFC648' in ln and not strict.match(ln):
                print('%-28s:%d: %s' % (fn, i, ln.strip()[:200]))