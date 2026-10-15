import os, sys, re

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'

# find functions that write a U32 to guest address 0x832E5AF8-ish, i.e. the ctype table base global.
# We look for the constant pair 0x832E5AF8 / 0x8330F004 style addresses in code, and for
# functions whose body contains the same 'lis r11,-31966' + 'addi r11,r11,-10016' sequence.
TARGET_SEQ = [re.compile(r'ctx\.r11\.s64 = -2094923776;'), re.compile(r'ctx\.r11\.s64 = ctx\.r11\.s64 \+ -10016;')]

files = sorted([f for f in os.listdir(BASE) if f.endswith('.cpp') and f.startswith('pinyon_shift_recomp')])
found = []
for fn in files:
    with open(os.path.join(BASE, fn), 'r', encoding='utf-8', errors='replace') as f:
        txt = f.read()
    if all(p.search(txt) for p in TARGET_SEQ):
        lines = txt.split('\n')
        # find DEFINE_REX_FUNC names and the lines where the seq occurs
        cur = None
        for i, ln in enumerate(lines, 1):
            m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', ln)
            if m:
                cur = m.group(1)
            if TARGET_SEQ[0].search(ln):
                found.append((fn, cur, i))
print('functions referencing the ctype-table global sequence (%d sites):' % len(found))
seen = {}
for fn, name, i in found:
    seen.setdefault(name, []).append((fn, i))
for name, sites in sorted(seen.items(), key=lambda kv: -len(kv[1])):
    print('  %-16s %d site(s)  e.g. %s:%d' % (name, len(sites), sites[0][0], sites[0][1]))