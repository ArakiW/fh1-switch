import sys, os

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'

def show(fn, start, end, header=True):
    p = os.path.join(BASE, fn)
    with open(p, 'r', encoding='utf-8', errors='replace') as f:
        lines = f.read().split('\n')
    if header:
        print('### %s lines %d..%d (file has %d lines)' % (fn, start, end, len(lines)))
    for i in range(max(1, start), min(len(lines), end) + 1):
        print('%d: %s' % (i, lines[i-1]))

if __name__ == '__main__':
    show(sys.argv[1], int(sys.argv[2]), int(sys.argv[3]))