import os, re
BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'
TARGETS = ['sub_82CFCCA8', 'sub_82CFCC28']

files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp') and 'recomp' in f])
callers = {}
for fn in files:
    with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    cur = None
    for i, ln in enumerate(lines, 1):
        m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', ln)
        if m:
            cur = m.group(1)
        for t in TARGETS:
            if re.search(r'(REX_TAIL_CALL\()?' + t + r'\(ctx, base\);?\)', ln):
                callers.setdefault(t, []).append((fn, i, cur))

for t in TARGETS:
    print('=== callers of %s ===' % t)
    for fn, i, cur in callers.get(t, []):
        print('   %s:%d  [in %s]' % (fn, i, cur))
        with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
            lines = f.read().split('\n')
        start = None
        name = None
        for j in range(i - 1, -1, -1):
            m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', lines[j])
            if m:
                name, start = m.group(1), j
                break
        end = i
        pat = re.compile(r'ctx\.(r(2[6-9]|30))\.(?:s64|u64|u32|s32)\s*=\s*(.+?);')
        last = {}
        for j in range(start, end + 1):
            mm = pat.search(lines[j])
            if mm:
                last[mm.group(2)] = (j + 1, mm.group(3).strip())
        for reg in ['r26', 'r27', 'r28', 'r29', 'r30']:
            if reg in last:
                print('        %-4s = %-28s (L%d)' % (reg, last[reg][1], last[reg][0]))
    print()