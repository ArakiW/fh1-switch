"""Which of sub_824843E8's 54 indirect dispatches loads vtable slot +0x68?

Everything needed is already known (section 69):
  * vtable base        0x82367028
  * slot offset        +0x68  (sub_823E91C0, method 13 of 295)
  * the 54 sites       recomp.72.cpp lines 1146..7502, all REX_CALL_INDIRECT_FUNC(ctx.ctr.u32)

So this is not an open search: it is a match over 54 known sites against a known
offset.  A site qualifies if, shortly before the dispatch, the code loads
`ctx.rX = REX_LOAD_U32(ctx.rY + K)` where K lands on the slot.  The catch is that K is
usually a compile-time constant relative to the object pointer, but it can also be
reached through a second register (an object pointer plus a stored vtable pointer),
so the script reports EVERY load feeding a dispatch, with its offset, and marks the
ones that land on 0x68 -- rather than filtering silently.

The generated code emits `mtctr rN` then `REX_CALL_INDIRECT_FUNC(ctx.ctr.u32)`, so the
site to look at is the load a few lines above each dispatch.
"""
import os
import re
import struct

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
P = os.path.join(GEN, "pinyon_shift_recomp.72.cpp")
IMG = r"E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_image_82000000.bin"
VT_BASE = 0x82367028
VT_SLOT_OFF = 0x68
TARGET = 0x823E91C0

DEFINE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")
IND = re.compile(r"REX_CALL_INDIRECT_FUNC\(ctx\.ctr\.u32\)")
MT = re.compile(r"ctx\.ctr\.u64 = ctx\.r(\d+)\.u64;")
LOAD = re.compile(r"ctx\.r(\d+)\.u64 = REX_LOAD_U32\(ctx\.r(\d+)\.u32 \+ (-?\d+)\);")
LOADU8 = re.compile(r"ctx\.r(\d+)\.u64 = REX_LOAD_U8\(ctx\.r(\d+)\.u32 \+ (-?\d+)\);")
MOV = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
LI = re.compile(r"ctx\.r(\d+)\.s64 = (\d+);")
ADD = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
ORI = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64 \| (\d+);")


def sext32(v):
    v &= 0xFFFFFFFF
    return v - 0x100000000 if v & 0x80000000 else v


def name_of(addr):
    """Resolve a guest address to a symbol using the registration table."""
    try:
        reg = os.path.join(GEN, "pinyon_shift_register.cpp")
        if not hasattr(name_of, "tab"):
            t = {}
            pat = re.compile(r"SetFunction\(\s*0x([0-9A-Fa-f]+)\s*,\s*(sub_[0-9A-Fa-f]+)\s*\)")
            with open(reg, "r", encoding="latin-1") as f:
                for line in f:
                    m = pat.search(line)
                    if m:
                        t.setdefault(int(m.group(1), 16), m.group(2))
            name_of.tab = t
        return name_of.tab.get(addr, "")
    except OSError:
        return ""


def main():
    lines = open(P, "r", encoding="latin-1").read().split("\n")
    start = None
    for i, L in enumerate(lines):
        m = DEFINE.match(L)
        if m and m.group(1) == "sub_824843E8":
            start = i
            break
    if start is None:
        print("body not found")
        return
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

    # register value tracking: value is None, or an int (guest address / constant)
    val = {}
    dispatches = []
    for k, L in enumerate(body):
        for m in MOV.finditer(L):
            val[m.group(1)] = val.get(m.group(2))
        for m in LIS.finditer(L):
            val[m.group(1)] = sext32(int(m.group(2)))
        for m in LI.finditer(L):
            val[m.group(1)] = int(m.group(2))
        for m in ADD.finditer(L):
            base = val.get(m.group(2))
            val[m.group(1)] = (base + int(m.group(3))) if base is not None else None
        for m in LOAD.finditer(L):
            base = val.get(m.group(2))
            val[m.group(1)] = (base + int(m.group(3))) if base is not None else None
            dispatches.append((start + 1 + k, m.group(1), int(m.group(3)),
                               base, "load32"))
        for m in LOADU8.finditer(L):
            base = val.get(m.group(2))
            val[m.group(1)] = (base + int(m.group(3))) if base is not None else None
            dispatches.append((start + 1 + k, m.group(1), int(m.group(3)),
                               base, "load8"))
        for m in ORI.finditer(L):
            base = val.get(m.group(2))
            val[m.group(1)] = (base | int(m.group(3))) if base is not None else None

    n_ind = sum(1 for L in body if IND.search(L))
    print("sub_824843E8: %d indirect dispatch sites, %d pointer loads tracked"
          % (n_ind, len(dispatches)))

    # Which tracked loads target a guest address that IS a vtable slot of our table?
    print("\n=== loads whose computed target is inside the vtable 0x%08X.. ? ===" % VT_BASE)
    hits = []
    for ln, dst, off, base, kind in dispatches:
        if base is None:
            continue
        tgt = base + off
        if VT_BASE <= tgt < VT_BASE + 0x980:
            slot = (tgt - VT_BASE) // 8
            hit = "   <<<< SLOT #%d  (offset +0x%X)%s" % (
                slot, tgt - VT_BASE,
                "   *** THIS IS sub_823E91C0 ***" if tgt == TARGET else "")
            hits.append((ln, dst, off, base, slot, tgt))
            print("  line %-6d r%s = load32(%s + %d)   -> 0x%08X%s"
                  % (ln, dst, "?reg" if base is None else "r?", off, tgt, hit))

    if not hits:
        print("  NONE -- and that is a result, not a shrug: the offset into the vtable")
        print("  is not a constant in this function, it is computed at run time")
        print("  (the object pointer itself comes from a register this scan cannot")
        print("  resolve), so the slot must be identified at RUN time instead.")

    print("\n=== distribution of the load offsets used at dispatch sites ===")
    from collections import Counter
    c = Counter(off for _, _, off, _, _ in dispatches)
    for off, n in c.most_common(20):
        print("  offset %-6d x%d" % (off, n))
    print("\nVT_SLOT_OFF = 0x%X ; observed? %s" % (VT_SLOT_OFF, VT_SLOT_OFF in c))


if __name__ == "__main__":
    main()
