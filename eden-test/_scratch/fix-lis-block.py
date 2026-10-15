import re
from pathlib import Path

P = Path(r"E:\AI\FH1_SWITCH\eden-test\_scratch\literal-addrs.py")
t = P.read_text(encoding="utf-8")

# Replace the whole "m = LIS.search(ln) ... continue" block, whatever it currently
# says, with one correct version.  Two previous patches edited single lines: the
# first added a bogus guard, the second replaced the assignment with a comment and
# deleted it.  Both were caught by the control, and both argue for replacing a
# BLOCK rather than a line.
pat = re.compile(r"    m = LIS\.search\(ln\)\n(?:.*\n)*?        continue\n", re.M)
new = (
    "    # `lis rN,-32255` leaves -32255*65536 == -2113863680 in the recomp, and that\n"
    "    # is the literal that appears in `ctx.rN.s64 = ...;`.  The value is ALREADY\n"
    "    # shifted; shifting a second time annihilated the lis part and left the bare\n"
    "    # displacement (0x00003B34 in one earlier run).  A bare\n"
    "    # `ctx.rN.s64 = <number>;` is the decompiled lis result -- the `// lis` comment\n"
    "    # sits on the PREVIOUS line, so guarding on `\"lis \" in ln` matches nothing.\n"
    "    m = LIS.search(ln)\n"
    "    if m:\n"
    "        reg[m.group(1)] = u32(int(m.group(2)))\n"
    "        continue\n"
)
t2, n = pat.subn(new, t, count=1)
if n != 1:
    print("FAIL: LIS block not matched (n=%d) -- inspect before rerunning" % n)
    raise SystemExit(1)
P.write_text(t2, encoding="utf-8")
print("LIS block replaced")