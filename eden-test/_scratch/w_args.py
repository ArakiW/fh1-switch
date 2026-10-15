import os, re
BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'

def show_ctx(fn, target, radius):
    path = os.path.join(BASE, fn)
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    # find the r26 / r27 / r28 / r29 / r30 definitions in the enclosing function
    cur_start = None
    cur_name = None
    for i, ln in enumerate(lines):
        m = re.search(r'DEFINE_REX_FUNC\(\s*([A-Za-z0-9_]+)\s*\)', ln)
        if m:
            cur_name, cur_start = m.group(1), i
        if cur_start is not None and i >= target:
            break
    end = i
    print('=== %s [%s] lines %d..%d ===' % (fn, cur_name, cur_start + 1, end + 1))
    pat = re.compile(r'ctx\.(r(2[6-9]|30))\.(?:s64|u64|u32|s32)\s*=\s*(.+?);')
    seen = {}
    for j in range(cur_start, end + 1):
        mm = pat.search(lines[j])
        if mm:
            seen.setdefault(mm.group(2), []).append((j + 1, mm.group(3).strip()))
    for reg in ['r26', 'r27', 'r28', 'r29', 'r30']:
        if reg in seen:
            last = seen[reg][-1]
            print('   %-4s last set at L%-6d = %s' % (reg, last[0], last[1]))
    print()

show_ctx('pinyon_shift_recomp.199.cpp', 28158, 0)
show_ctx('pinyon_shift_recomp.82.cpp', 27239, 0)