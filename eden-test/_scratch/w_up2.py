import os, re
BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'
TARGETS = ['sub_82CFCCA8', 'sub_82CFCC28']

files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp') and 'recomp' in f])
plain = re.compile(r'^\s*(' + '|'.join(TARGETS) + r')\(ctx, base\);')

for fn in files:
    with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    for i, ln in enumerate(lines):
        m = plain.match(ln)
        if not m:
            continue
        t = m.group(1)
        # enclosing function
        name = start = None
        for j in range(i, -1, -1):
            mm = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', lines[j])
            if mm:
                name, start = mm.group(1), j
                break
        end = i
        for j in range(i, min(len(lines), i + 12)):
            mm = re.search(r'DEFINE_REX_FUNC\(', lines[j])
            if mm:
                end = j - 1
                break
        pat = re.compile(r'ctx\.(r(?:2[6-9]|30))\.(?:s64|u64|u32|s32)\s*=\s*(.+?);')
        last = {}
        for j in range(start, end + 1):
            mm = pat.search(lines[j])
            if mm:
                last[mm.group(1)] = (j + 1, mm.group(2).strip())
        print('%-8s called from %s:%d  in [%s]' % (t, fn, i + 1, name))
        for reg in ['r26', 'r27', 'r28', 'r29', 'r30']:
            if reg in last:
                print('          %-4s = %-26s (L%d)' % (reg, last[reg][1], last[reg][0]))
        print()