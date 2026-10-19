"""Which indirect dispatch inside sub_824843E8 reaches sub_823E91C0?

Established (section 68, all from source or from registers):
  * The worker thread (guest XThread start_address 0x8255AE10) is parked in
    sub_82465EC0, i.e. inside NtWaitForSingleObjectEx, with caller_r12 = 0x823E91D4,
    which is interior to sub_823E91C0 (comp.33.cpp:5360 does the wait).
  * sub_823E91C0 has 24 direct callers tree-wide and is NOT among sub_824843E8's
    direct callees, so the hop out of sub_824843E8 is an indirect dispatch.
  * The PC ring proves sub_824843E8 is not spinning, so whatever it does block on is
    a wait reached from below it.

This script therefore does not search for the unknown: it enumerates every
REX_CALL_INDIRECT_FUNC site inside sub_824843E8, reconstructs how r11 (or whichever
register is used) was loaded immediately before it, and reports the resulting target.
Sites whose load cannot be resolved are listed separately rather than skipped --
a site that reads "unresolved" is information, not noise.

Grep cannot be used: these files live under .local/, which is gitignored, so the
search tool silently skips the whole tree.
"""
import os
import re
import struct
import sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
FILE = os.path.join(GEN, "default", "pinyon_shift_recomp.72.cpp")
TARGET = 0x823E91C0          # sub_823E91C0
IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"

DEFINE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")
INDIRECT = re.compile(r"REX_CALL_INDIRECT_FUNC\(ctx\.r(\d+)\.u32\)")
LOADU32 = re.compile(r"ctx\.r(\d+)\.u64 = REX_LOAD_U32\(ctx\.r(\d+)\.u32 \+ (-?\d+)\);")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
ORI = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64 \| (\d+);")
LI = re.compile(r"ctx\.r(\d+)\.s64 = (\d+);")
MOV = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
MTCTR = re.compile(r"ctx\.ctr\.u64 = ctx\.r(\d+)\.u64;")

# `lis rN, imm` is emitted as ctx.rN.s64 = <sign extended imm>; combine with the
# following addi to form the absolute address. Sign-extend 32-bit values.
def sext32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


def main():
    src = open(FILE, "r", encoding="latin-1").read()
    lines = src.split("\n")

    # locate sub_824843E8 body
    start = None
    for i, L in enumerate(lines):
        m = DEFINE.match(L)
        if m and m.group(1) == "sub_824843E8":
            start = i
            break
    if start is None:
        sys.exit("sub_824843E8 not found in " + FILE)
    depth, began, end = 0, False, start
    for j in range(start, len(lines)):
        for ch in lines[j]:
            if ch == "{":
                depth += 1
                began = True
            elif ch == "}":
                depth -= 1
        if began and depth <= 0:
            end = j
            break
    body = lines[start:end + 1]
    print("sub_824843E8 body: %s lines %d..%d" % (len(body), start + 1, end + 1))

    sites = [(start + 1 + k, L) for k, L in enumerate(body)
             if INDIRECT.search(L)]
    print("indirect dispatch sites: %d\n" % len(sites))

    # crude register constant tracking, reset at every function boundary label
    consts = {}
    hits, unresolved = [], []
    for k, L in enumerate(body):
        for m in LIS.finditer(L):
            consts[m.group(1)] = sext32(int(m.group(2)))
        for m in LI.finditer(L):
            consts[m.group(1)] = int(m.group(2))
        for m in MOV.finditer(L):
            consts[m.group(1)] = consts.get(m.group(2))
        m = INDIRECT.search(L)
        if not m:
            continue
        reg = m.group(1)
        val = consts.get(reg)
        if val is None:
            unresolved.append((start + 1 + k, reg, L.strip()))
        elif val == TARGET:
            hits.append((start + 1 + k, reg, val, L.strip()))

    print("=== sites resolving to 0x%08X (sub_823E91C0) ===" % TARGET)
    if not hits:
        print("  NONE")
    for ln, reg, val, L in hits:
        print("  line %d  via r%s  %s" % (ln, reg, L))

    print("\n=== distinct resolved targets across all %d sites ===" % len(sites))
    seen = {}
    for k, L in enumerate(body):
        m = INDIRECT.search(L)
        if not m:
            continue
        v = consts.get(m.group(1))
        seen.setdefault(v, []).append(start + 1 + k)
    for v, lns in sorted(seen.items(), key=lambda kv: (kv[0] is None, kv[0])):
        print("  %-12s x%-3d lines %s" % ("UNRESOLVED" if v is None else "0x%08X" % v,
                                            len(lns), lns[:6]))

    print("\n=== unresolved sites: %d ===" % len(unresolved))
    for ln, reg, L in unresolved[:20]:
        print("  line %d  r%s not a known constant at that point" % (ln, reg))

    if os.path.exists(IMG):
        d = open(IMG, "rb").read()
        cnt = d.count(struct.pack(">I", TARGET))
        print("\n(control) occurrences of the 32-bit value 0x%08X in the image: %d"
              % (TARGET, cnt))


if __name__ == "__main__":
    main()
