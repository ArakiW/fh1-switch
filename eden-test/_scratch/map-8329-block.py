#!/usr/bin/env python3
"""Map the whole 0x8329xxxx neighbourhood and find who initialises the callback list.

The wall: sub_82A7C890 drains a circular callback list under the critical section at
0x83296E20.  The list is terminated by a sentinel node whose address IS the head word,
0x83296E6C, and the walk only stops when node->next == 0x83296E6C.  The WALK probe has
been reporting last_begin=00000000 last_elems=0 all session, i.e. the head is 0, so the
sentinel test never matches and the walk dereferences and CALLS through wild pointers.
That accounts for the 86%-of-kernel-calls critical section traffic, the wild-pointer
storm, and graphics never being entered at all.

A circular intrusive list with head == its own address is initialised by storing the
sentinel's address into itself.  Somebody has to do that.  This enumerates EVERY addi off
the 0x83290000 base in all 233 recomp TUs, groups the offsets per function, and reports
which functions touch the 0x6E6C / 0x6E70 pair -- that pair is the candidate initialiser.

Positive control: the extractor must find the offsets that earlier rounds already located,
namely +0x6E20 (the critical section) and +0x6E6C (the list head), both inside
sub_82A7C890 / sub_82A7C8F8.  If those are missing, the form is wrong and the map is void.
"""
import re
from collections import defaultdict
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
BASE = 0x83290000
# Do NOT hand-convert these.  Two passes got 28220 wrong twice (0x6E6C, then 0x6E5C; it is
# 0x6E3C), and the positive control caught both.  They are read out of the source instead.
# In sub_82A7C890 the two addi immediates off the base are the critical section and the
# list head; the head sits 0x1C after a 24-byte CRITICAL_SECTION.
DRAIN_FN = "sub_82A7C890"
RE_ADDI_IMM = re.compile(r"ctx\.(r\d+)\.s64 = ctx\.(r\d+)\.s64 \+ (-?\d+);")
CS = HEAD = None
for _f in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    _t = _f.read_text(encoding="utf-8", errors="replace")
    _m = re.search(r"^DEFINE_REX_FUNC\(%s\) \{" % DRAIN_FN, _t, re.M)
    if not _m:
        continue
    _nxt = re.search(r"^DEFINE_REX_FUNC\(", _t[_m.end():], re.M)
    _end = _m.end() + _nxt.start() if _nxt else len(_t)
    imms = sorted({int(a.group(3)) for a in RE_ADDI_IMM.finditer(_t[_m.end():_end])})
    print("=== immediates addi'd off the base inside %s ===" % DRAIN_FN)
    for i in imms:
        print("    +%-6d  =  +0x%04X  ->  guest 0x%08X" % (i, i, BASE + i))
    CS, HEAD = imms[0], imms[1]
    break
if CS is None:
    print("  could not read the immediates -- stop")
    raise SystemExit(1)
WANT = {CS, HEAD, HEAD + 4}

FUNC = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\) \{", re.M)
RE_EMIT = re.compile(r"ctx\.(r\d+)\.s64 = (-?\d+);")
RE_ADDI = re.compile(r"ctx\.(r\d+)\.s64 = ctx\.(r\d+)\.s64 \+ (-?\d+);")
RE_OFF  = re.compile(r"ctx\.r(\d+)\.u32 \+ (-?\d+)\)")

def sgn(v):
    return v - (1 << 32) if v >= (1 << 31) else v

want = sgn(BASE)
per_fn = defaultdict(set)   # function -> {offset, ...}
where = defaultdict(list)   # offset -> [(func, file, line)]

files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
for f in files:
    txt = f.read_text(encoding="utf-8", errors="replace")
    funcs = [(m.start(), m.group(1)) for m in FUNC.finditer(txt)]
    if not funcs:
        continue
    # Which registers hold the base?  A function re-loads the base with lis each time, so
    # scan each "lis base" occurrence and take the addi that follows inside the same body.
    for i, m in enumerate(RE_EMIT.finditer(txt)):
        if int(m.group(2)) != want:
            continue
        reg = m.group(1)
        end = len(txt)
        host = None
        for j, (pos, nm) in enumerate(funcs):
            nxt = funcs[j + 1][0] if j + 1 < len(funcs) else len(txt)
            if pos <= m.start() < nxt:
                host = nm
                end = nxt
                break
        if host is None:
            continue
        seg = txt[m.start():end]
        for a in RE_ADDI.finditer(seg):
            if a.group(2) != reg:
                continue
            off = int(a.group(3))
            if off < 0:
                off += 1 << 16
            per_fn[host].add(off)
            where[off].append((host, f.name, txt.count("\n", 0, m.start() + a.start()) + 1))

# Control
print("=== POSITIVE CONTROL: offsets +0x%X (critsec) and +0x%X (head) must be present ===" % (CS, HEAD))
ok = True
for o in (CS, HEAD):
    n = len(where.get(o, []))
    names = sorted({h[0] for h in where.get(o, [])})
    print("  +0x%04X : %d function(s)  %s" % (o, n, ", ".join(names)))
    if n == 0:
        ok = False
if not ok:
    print("  CONTROL FAILED -- the form is wrong, stop.")
    raise SystemExit(1)
print("  CONTROL OK\n")

print("=== functions touching the list pair +0x%04X / +0x%04X ===" % (HEAD, HEAD + 4))
touches = set()
for o in WANT:
    for h, fn, line in where.get(o, []):
        touches.add((h, fn, line))
for h, fn, line in sorted(touches):
    offs = sorted(per_fn[h])
    print("  %-14s %s:%d" % (h, fn, line))
    print("      offsets off 0x%08X: %s" % (BASE, ", ".join("+0x%X" % o for o in offs)))
print()

print("=== the whole 0x8329 neighbourhood: offsets ranked by how many functions use them ===")
rank = sorted(where.items(), key=lambda kv: -len(kv[1]))
for o, users in rank[:26]:
    names = sorted({u[0] for u in users})
    mark = ""
    if o in WANT:
        mark = "   <== the list"
    print("  +0x%06X  %3d users  %s%s" % (o, len(users), ", ".join(names[:5]), mark))
print()
print("  total distinct offsets in the block: %d   total users: %d"
      % (len(where), sum(len(v) for v in where.values())))
print()
print("  An initialiser for a self-referential sentinel stores 0x83296E6C into 0x83296E6C.")
print("  Look for a function that, at offset +0x%04X, stores a register holding the" % HEAD)
print("  address 0x%08X -- i.e. addi rX, base, %d." % (BASE + HEAD, HEAD))
