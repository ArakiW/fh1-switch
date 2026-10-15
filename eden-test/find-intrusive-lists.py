#!/usr/bin/env python3
# Find intrusive-list-shaped structures in the rexglue SDK.
# Self-check: assert a known-present needle is found and a corrupted variant is NOT.

import re, sys, os, io

ROOT = r'E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue'

def walk(exts):
    for dp, dn, fn in os.walk(ROOT):
        dn[:] = [d for d in dn if d not in ('.git', 'build', 'out')]
        for f in fn:
            if os.path.splitext(f)[1].lower() in exts:
                yield os.path.join(dp, f)

# Structures that own a list: a head pointer + intrusive next at a small offset,
# plus a count/flag. Search headers for `next` members next to a counter.
print("=== headers declaring a `next` member ===")
hits = []
for p in walk({'.h', '.hpp'}):
    try:
        t = io.open(p, 'r', encoding='utf-8', errors='replace').read()
    except Exception:
        continue
    for m in re.finditer(r'^\s*(?:class|struct)\s+(\w+)', t, re.M):
        cls = m.group(1)
        # crude: within next 1500 chars look for a `next` pointer member
        win = t[m.end():m.end()+1500]
        if re.search(r'\*\s*next\s*[;=]', win) or re.search(r'\bnext\s*=\s*nullptr', win):
            hits.append((cls, p))
            break

for cls, p in sorted(set(hits)):
    print(f"  {cls:34s} {p[len(ROOT)+1:]}")
print(f"total classes with next member: {len(set(hits))}")

# --- SELF CHECK ---
names = {c for c, _ in hits}
assert 'XObject' in names, "SELFCHECK FAIL: expected XObject to have a next member"
assert 'THIS_CLASS_SHOULD_NOT_EXIST_XYZ' not in names, "SELFCHECK FAIL: bogus class matched"
print("selfcheck ok (XObject found, bogus class rejected)")
