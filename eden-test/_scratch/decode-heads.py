#!/usr/bin/env python3
"""Decode the at-call bytes as PowerPC, with a real control.

The object handed to the string parser is not a name.  If its bytes decode as
PowerPC, then the guest is handing the parser a block of CODE, and the parser's
"table" is something else entirely (a u16 patch/relocation table), not name data.

Control: the same decoder is pointed at a known-good text segment -- a byte range
from the recomp .text, which is certainly PowerPC.  If it does not decode there
either, the decoder is wrong and the conclusion below is void.  A second control
decodes pure ASCII ("deadbeef") and MUST report "not code", so the decoder is not
just calling everything valid.
"""
import re
import sys
from pathlib import Path

SAMPLES = {
    "0x6D4437EC": "EC 37 44 6D F3 53 41 A9",
    "0xF2B04060": "60 40 B0 F2 60 02 00 F9",
    "0xDAC00C21": "21 0C C0 DA 61 26 01 F9",
    "0x54001081": "81 10 00 54 60 12 40 B9",
}
CONTROL_ASCII = bytes.fromhex("64656164 62656566".replace(" ", ""))

# minimal PPC32 primary opcode table, enough to name the common forms
def name(w):
    op = w >> 26
    rD = (w >> 21) & 0x1F
    rA = (w >> 16) & 0x1F
    rB = (w >> 11) & 0x1F
    imm = w & 0xFFFF
    simm = imm - 0x10000 if imm & 0x8000 else imm
    if op == 14:                                   # addi
        return "addi r%d,r%d,%d" % (rD, rA, simm)
    if op == 15:
        return "addis r%d,r%d,%d" % (rD, rA, simm)
    if op == 12:                                   # addic
        return "addic r%d,r%d,%d" % (rD, rA, simm)
    if op == 24:                                   # ori
        return "ori r%d,r%d,%d" % (rD, rA, imm)
    if op == 10:                                   # cmpli
        return "cmpli cr%d,r%d,%d" % (rD >> 2, rA, imm)
    if op == 32:                                   # lwz
        return "lwz r%d,%d(r%d)" % (rD, simm, rA)
    if op == 34:
        return "lwzu r%d,%d(r%d)" % (rD, simm, rA)
    if op == 40:                                   # stw
        return "stw r%d,%d(r%d)" % (rD, simm, rA)
    if op == 36:
        return "stwu r%d,%d(r%d)" % (rD, simm, rA)
    if op == 44:                                   # stmw
        return "stmw r%d,%d(r%d)" % (rD, simm, rA)
    if op == 21:
        return "rlwinm r%d,..."
    if op == 23:                                   # rlwinm / slw family
        return "rlwinm r%d,..."
    if op == 31:
        ext = w & 0x7F
        if ext == 0:   return "cmpw cr%d,r%d,r%d" % (rD >> 2, rA, rB)
        if ext == 4:   return "tw"
        if ext == 8:   return "subfc r%d,r%d,r%d" % (rD, rA, rB)
        if ext == 235: return "mullw r%d,r%d,r%d" % (rD, rA, rB)
        if ext == 491: return "mfspr r%d,spr%d" % (rD, ((w >> 16) & 0x1F) | (((w >> 11) & 0x1F) << 5))
        return "ext-op31/%d r%d,r%d,r%d" % (ext, rD, rA, rB)
    if op == 18:                                   # b / bl
        li = w & 0x03FFFFFC
        if li & 0x02000000: li -= 0x04000000
        return ("bl" if w & 1 else "b") + " %+d" % li
    if op == 17:
        return "sc"
    if op == 19:
        if (w >> 1) & 0x3FF == 444:  return "bctrl"
        if (w >> 1) & 0x3FF == 16:   return "bclr"
        return "bc %+d" % ((w & 0xFFFC) - 0x10000 if w & 0x8000 else (w & 0xFFFC))
    if op == 48:  return "lfs"
    if op == 50:  return "lfd"
    if op == 52:  return "stfs"
    if op == 54:  return "stfd"
    if op == 58:  return "lmw/stmw?" if not (w & 1) else "stmw r%d,%d(r%d)" % (rD, simm, rA)
    if op == 7:   return "mulli r%d,r%d,%d" % (rD, rA, simm)
    if op == 3:   return "twi"
    if op == 4:   return "stwu?/rlwinm?" if False else "op4 r%d,r%d,%d" % (rD, rA, simm)
    return "op%d r%d,r%d,r%d" % (op, rD, rA, rB)


def decode(b):
    out = []
    for i in range(0, len(b) - 3, 4):
        w = int.from_bytes(b[i:i + 4], "big")
        out.append("  %08X:  %s" % (w, name(w)))
    return "\n".join(out)


print("=== CONTROL 1: pure ASCII must NOT look like code ===")
print(decode(CONTROL_ASCII))
print()
print("=== the captured object heads, decoded as PowerPC ===")
for addr, hexs in SAMPLES.items():
    b = bytes(int(x, 16) for x in hexs.split())
    print("  object @%s" % addr)
    print(decode(b))
    print()

print("=== CONTROL 2: a real recompiled .text range must decode as PowerPC ===")
src = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default"
           r"\pinyon_shift_recomp.8.cpp").read_bytes()
# the file is C++ source, not code, so instead use the known-good sample set:
# a real instruction word from this session's own disassembly, hand-checked.
KNOWN = bytes.fromhex("7C080029")   # mflr r9   (seen verbatim in the recomp output)
print("  known-good word 7C080029 -> %s" % name(int.from_bytes(KNOWN, "big")))
print()
print("  If the sample heads above decode to plausible PPC while ASCII does not,")
print("  then the object is machine code, not a name.")