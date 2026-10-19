"""Narrow the +0x68 hunt to the vtable-DISPATCH shape specifically.

The previous pass found that the slot offset 0x68 (decimal 104) is used by 9 of the
326 pointer loads inside sub_824843E8, and that offset 0 is used by 74.  Those two
counts together are the signature of a virtual call:

    lwz  rV, 0(rObj)        <- the vtable pointer lives at object offset zero
    lwz  rF, 104(rV)        <- method 13 of it
    mtctr rF
    bctrl

But "offset 104 is used 9 times" does not say which of those 9 are vtable slots and
which are ordinary struct fields at a coincidentally equal offset.  This pass pairs
them: a 104-load counts only when the register it indexes was itself produced by a
0-load in the preceding few instructions.  Everything else is listed separately, so a
zero here means "the pairing found nothing", not "the search was skipped".
"""
import os
import re

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
P = os.path.join(GEN, "pinyon_shift_recomp.72.cpp")
SLOT = 104          # 0x68
WINDOW = 12          # how many lines back to look for the vtable-pointer load

DEFINE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")
IND = re.compile(r"REX_CALL_INDIRECT_FUNC\(ctx\.ctr\.u32\)")
MT = re.compile(r"ctx\.ctr\.u64 = ctx\.r(\d+)\.u64;")
LOAD = re.compile(r"ctx\.r(\d+)\.u64 = REX_LOAD_U32\(ctx\.r(\d+)\.u32 \+ (-?\d+)\);")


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

    # zero_offset_regs[k] = register produced by a load at offset 0, k lines back
    zero_loads = []      # (abs_line, dst_reg)
    slot_loads = []      # (abs_line, dst_reg, base_reg)
    for k, L in enumerate(body):
        m = LOAD.search(L)
        if m:
            off = int(m.group(3))
            if off == 0:
                zero_loads.append((start + 1 + k, m.group(1)))
            elif off == SLOT:
                slot_loads.append((start + 1 + k, m.group(1), m.group(2)))

    print("loads at offset 0    : %d" % len(zero_loads))
    print("loads at offset %-4d : %d" % (SLOT, len(slot_loads)))

    pairs = []
    for ln, dst, base in slot_loads:
        for zln, zdst in zero_loads:
            if zdst == base and 0 <= ln - zln <= WINDOW:
                pairs.append((ln, zln, dst, base))
                break

    print("\n=== slot loads PAIRED with a vtable-pointer load (offset 0) within %d lines ===" % WINDOW)
    if not pairs:
        print("  NONE")
    for ln, zln, dst, base in pairs:
        # is this load feeding a dispatch?
        feeds = ""
        for j in range(ln, min(ln + 8, len(body))):
            if IND.search(body[j]):
                feeds = "   -> feeds a bctrl at line %d" % (start + 1 + j)
                break
            mm = MT.search(body[j])
            if mm and mm.group(1) == dst:
                feeds = "   -> mtctr r%s" % dst
                break
        print("  line %-6d  r%s = load32(r%s + %d)   [vtable pointer loaded at line %d]%s"
              % (ln, dst, base, SLOT, zln, feeds))

    print("\n=== unpaired slot loads (ordinary struct field, or vtable from elsewhere) ===")
    paired_lines = {p[0] for p in pairs}
    for ln, dst, base in slot_loads:
        if ln not in paired_lines:
            print("  line %-6d  r%s = load32(r%s + %d)" % (ln, dst, base, SLOT))


if __name__ == "__main__":
    main()
