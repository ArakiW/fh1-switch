import os, re

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'
files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp') and 'recomp' in f])

call_re = re.compile(r'^\s*sub_82CFC648\(ctx, base\);')
r5_set = re.compile(r'ctx\.r5\.(?:s64|u64|u32|s32)\s*=\s*(.+?);\s*$')

ctype_path = []   # r5 low byte likely nonzero -> ctype calls execute
no_ctype = []

for fn in files:
    with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    curfn = None
    for i, ln in enumerate(lines):
        m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', ln)
        if m:
            curfn = m.group(1)
        if call_re.match(ln):
            # walk back to find last assignment to r5
            val = None
            for j in range(i - 1, max(-1, i - 30), -1):
                mm = r5_set.search(lines[j])
                if mm:
                    val = mm.group(1).strip()
                    vline = j + 1
                    break
            zero = (val is not None) and val in ('0', '0u')
            rec = (fn, i + 1, curfn, val, vline)
            (no_ctype if zero else ctype_path).append(rec)

print('TOTAL sub_82CFC648 call sites: %d' % (len(ctype_path) + len(no_ctype)))
print('  r5 explicitly 0  -> ctype calls SKIPPED : %d' % len(no_ctype))
print('  r5 not provably 0 -> ctype calls MAY run  : %d' % len(ctype_path))
print()
print('### call sites where r5 is NOT provably zero (ctype path reachable) ###')
agg = {}
for fn, ln, curfn, val, vline in ctype_path:
    agg.setdefault((curfn, val), []).append('%s:%d' % (fn, ln))
for (curfn, val), sites in sorted(agg.items(), key=lambda kv: -len(kv[1])):
    print('  %-16s r5=%-28s x%-3d %s' % (curfn, val, len(sites), ', '.join(sites[:5])))