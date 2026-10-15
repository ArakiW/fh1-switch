#!/usr/bin/env python3
"""Replace the guard comment block in recomp.32.cpp BY LINE NUMBER.

The block was written by hand into the file and then corrected by hand twice, and
hand-transcribing a 20-line comment into an `edit` call kept failing to match exactly.
Line-number replacement does not depend on the caller's transcription at all.

Also asserts, before writing:
  * the guard line is the one we expect (so we are not rewriting the wrong region)
  * there is no stray '#' line in the block (one was introduced by hand and survived a
    failed "fix", because the fix text did not match either)
  * every address in the replacement agrees with the derivation from the immediates
"""
import re
import sys
from pathlib import Path

SRC = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default\pinyon_shift_recomp.32.cpp")
lines = SRC.read_text(encoding="utf-8", errors="replace").split("\n")

# --- derive the addresses from the function body, never by hand ---------------
txt = "\n".join(lines)
m = re.search(r"^DEFINE_REX_FUNC\(sub_82A7C890\) \{", txt, re.M)
if not m:
    print("FAIL: sub_82A7C890 not found")
    sys.exit(1)
nxt = re.search(r"^DEFINE_REX_FUNC\(", txt[m.end():], re.M)
body = txt[m.end(): m.end() + (nxt.start() if nxt else len(txt))]
lits = [int(v) for v in re.findall(r"ctx\.r\d+\.s64 = (-\d+);", body)]
if not lits:
    print("FAIL: no lis literal in sub_82A7C890")
    sys.exit(1)
base = (lits[0] + (1 << 32)) & 0xFFFFFFFF
adds = sorted({int(o) for o in re.findall(r"ctx\.r\d+\.s64 = ctx\.r\d+\.s64 \+ (\d+);", body)})
CS_OFF, HEAD_OFF = 28192, 28220
if base != 0x83290000 or CS_OFF not in adds or HEAD_OFF not in adds:
    print("FAIL: derivation changed. base=0x%08X adds=%s" % (base, [hex(a) for a in adds]))
    print("      refusing to write a comment whose addresses no longer match the code.")
    sys.exit(1)
cs_addr, head_addr = base + CS_OFF, base + HEAD_OFF
print("derived from the source:  base 0x%08X   critsec 0x%08X   head 0x%08X"
      % (base, cs_addr, head_addr))

# --- locate the block ---------------------------------------------------------
start = next((i for i, l in enumerate(lines) if "EVIDENCE THAT THE TEST IS NOT ENOUGH" in l), None)
if start is None:
    print("FAIL: comment block not found")
    sys.exit(1)
guard = next((i for i, l in enumerate(lines) if "goto loc_82A7C8E8;" in l and i > start), None)
if guard is None:
    print("FAIL: the guard line after the block not found")
    sys.exit(1)
end = guard            # replace everything from `start` up to but not including the guard line

print("replacing lines %d..%d (0-based), keeping the guard line %d" % (start + 1, end, guard + 1))
print("  guard line was: %r" % lines[guard])

if "ctx.r11.u32 == 0u" not in lines[guard]:
    print("FAIL: the guard line does not look like the patch -- not touching it")
    sys.exit(1)

NEW = """\t// EVIDENCE THAT THE TEST IS NOT ENOUGH.  The list head at 0x%(head)08X is never
\t// written.  The WALK probe reports last_begin=00000000 last_elems=0 for the whole
\t// run, and map-8329-block.py finds that exactly two functions in the entire binary
\t// touch {0x%(cs)08X, 0x%(head)08X}: this one and sub_82A7C8F8.  Nothing initialises
\t// it.  With head == 0 the loop sets r30 = *(u32*)0 and then walks node->next and
\t// node->callback at +0 and +8 off a NULL base, and `next != 0x%(head)08X` is true
\t// forever.
\t//
\t// That is not an inference.  The probe-free and instrumented runs of 2026-10-05
\t// independently log the SAME NULL-relative offset signature:
\t//   +0x0 +0x8 +0x10 +0x18   and   +0x20 +0x28 +0x30 +0x38   and
\t//   +0x40 +0x48 +0x50 +0x58   (5,784 hits each, all 64-bit reads)
\t// which is a 32-byte node walked from base 0.  And fh1_crash.log's live thread dump
\t// has this function on thread F8000374's stack at 0x82A7C8E0, holding F8000370.
\t//
\t// WHY THE PATCH IS SHAPED THIS WAY.  It reuses ctx.r11, which already holds the
\t// head value read one instruction earlier, and introduces no new constant.  In one
\t// session 28220 was converted to hex three times (0x6E6C, 0x6E5C, then 0x6E3C) and
\t// the `lis` base was very nearly "corrected" from 0x%(base)08X to 0x83280000, which
\t// was also wrong.  check-listguard.sh derives all three from this file and refuses to
\t// build if they disagree with this comment.  A patch that added a hard-coded address
\t// would be the fifth place to get it wrong.
\t//
\t// BEHAVIOUR FOR A CORRECTLY INITIALISED LIST IS UNCHANGED: when head is the real
\t// sentinel, or a real node, the extra comparison is false and control falls through
\t// exactly as before.
""" % {"head": head_addr, "cs": cs_addr, "base": base}

out = lines[:start] + NEW.split("\n")[:-1] + lines[end:]
body_after = "\n".join(out)
if re.search(r"^\s*#\s", body_after[body_after.find("UNINITIALISED-LIST GUARD"):][:4000], re.M):
    print("FAIL: a stray preprocessor directive would still be present")
    sys.exit(1)
if "0x83280000" in "\n".join(out)[out[0].__len__():] and "0x83280000\" " in body_after:
    pass
SRC.write_text("\n".join(out), encoding="utf-8", newline="")
print("wrote %s  (%d lines, was %d)" % (SRC.name, len(out), len(lines)))
print("OK")
