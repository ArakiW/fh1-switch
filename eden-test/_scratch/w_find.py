import sys, os, re, io

BASE = r'E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default'

def read_text(path):
    with open(path, 'r', encoding='utf-8', errors='replace') as f:
        return f.read()

def locate(path, name):
    txt = read_text(path)
    lines = txt.split('\n')
    hits = []
    pat_def = re.compile(r'^[A-Za-z_].*\b' + re.escape(name) + r'\s*\(')
    for i, ln in enumerate(lines):
        if name in ln:
            hits.append((i+1, ln.rstrip()[:300]))
    return lines, hits

if __name__ == '__main__':
    path = sys.argv[1]
    name = sys.argv[2]
    lines, hits = locate(path, name)
    print('TOTAL LINES: %d' % len(lines))
    print('HITS for %s: %d' % (name, len(hits)))
    for n, t in hits[:60]:
        print('%d: %s' % (n, t))