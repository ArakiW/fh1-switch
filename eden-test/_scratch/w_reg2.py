import re, os, sys

REG = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp'

with open(REG, 'r', encoding='utf-8', errors='replace') as f:
    lines = f.read().split('\n')

# 1) what registrar-> methods exist?
from collections import Counter
cnt = Counter()
for ln in lines:
    m = re.search(r'registrar->(\w+)\(', ln)
    if m:
        cnt[m.group(1)] += 1
print('registrar methods:')
for k, v in cnt.most_common():
    print('   %-22s %d' % (k, v))

print()
print('total lines: %d' % len(lines))
print()
print('--- sample around line 100-140 ---')
for i in range(100, 145):
    print('%d: %s' % (i, lines[i-1]))