import os, re

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'

CALLERS = ['sub_82CC6548', 'sub_82CC64F8', 'sub_8240ACB0', 'sub_8240A848']

files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp')])

callers_of = {c: [] for c in CALLERS}
# functions that materialise 0x8321D9A8 and STORE through it
lis_re = re.compile(r'ctx\.r(\d+)\.s64 = -2094923776;')   # lis rN,-31966  -> 0x83220000
store_re = re.compile(r'REX_STORE_U\w+\(ctx\.r(\d+)\.u32 \+ (200|0xC8)\)')
dot9a8_re = re.compile(r'0[xX][dD]9[aA]8|0[xX]8321[dD]')

writers = []
cur = {}
for fn in files:
    path = os.path.join(BASE, fn)
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        curfn = None
        lis_regs = set()
        lines = []
        for i, ln in enumerate(f, 1):
            m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', ln)
            if m:
                curfn = m.group(1)
                lis_regs = set()
            for c in CALLERS:
                if c != curfn and re.search(r'\b' + c + r'\(ctx, base\);', ln):
                    callers_of[c].append((fn, curfn, i))
            m2 = lis_re.search(ln)
            if m2:
                lis_regs.add(m2.group(1))
            if dot9a8_re.search(ln):
                writers.append((fn, curfn, i, 'LITERAL', ln.strip()[:200]))
            m3 = store_re.search(ln)
            if m3 and m3.group(1) in lis_regs:
                writers.append((fn, curfn, i, 'STORE+200 after lis -31966', ln.strip()[:200]))
        # end

print('### Writers touching guest 0x8321D9A8 (literal or store-after-lis) ###')
if writers:
    for w in writers:
        print('  %s:%d [%s] (%s) %s' % w)
else:
    print('  NONE FOUND')

print()
print('### Callers of the 4 sub_8240A7E8 wrappers (bounded reachability check) ###')
for c in CALLERS:
    hits = callers_of[c]
    print('  %s -> %d call site(s)' % (c, len(hits)))
    seen = {}
    for fn, curfn, i in hits:
        seen.setdefault(curfn, []).append('%s:%d' % (fn, i))
    for k, v in sorted(seen.items()):
        print('      %-18s %s' % (k, ', '.join(v[:6])))