import os, re, sys

REG = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp'

targets = [int(t, 16) for t in sys.argv[1:]]

# Build a list of (addr, line) for SetFunction and any Set* name calls
want = set(targets)
res = {t: [] for t in targets}

pat = re.compile(r'(0x[0-9A-Fa-f]{6,8})')
with open(REG, 'r', encoding='utf-8', errors='replace') as f:
    lines = f.read().split('\n')

for i, ln in enumerate(lines, 1):
    if 'SetFunction' in ln or 'SetName' in ln or 'SetVariable' in ln or 'SetData' in ln:
        m = pat.search(ln)
        if m:
            a = int(m.group(1), 16)
            if a in want:
                res[a].append((i, ln.strip()[:300]))

# also: name lines look like  SetName(0x..., "name")
for a in targets:
    print('=== 0x%08X ===' % a)
    hits = res[a]
    if hits:
        for i, t in hits:
            print('   L%d: %s' % (i, t))
    else:
        print('   (no SetFunction/SetName/SetVariable entry)')