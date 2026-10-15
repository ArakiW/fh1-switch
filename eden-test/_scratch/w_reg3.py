import re, os
REG = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp'
with open(REG, 'r', encoding='utf-8', errors='replace') as f:
    lines = f.read().split('\n')
other = [(i, ln.strip()) for i, ln in enumerate(lines, 1)
         if ln.strip() and 'SetFunction' not in ln and not ln.strip().startswith('//')
         and ln.strip() not in ('{', '}', '')]
print('non-SetFunction, non-comment, non-brace lines: %d' % len(other))
for i, ln in other[:40]:
    print('  %d: %s' % (i, ln[:200]))