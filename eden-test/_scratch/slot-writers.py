"""Every guest function that references the handle slot 0x832E6404, and whether it
STORES into it or only READS it.

Why static, not a probe: the guest objects are PREBUILT (ffbuild archives), so
editing pinyon_shift_pch.h to instrument REX_STORE_U32 changes nothing at all -- the
already-compiled .o files keep their own copy.  That was measured, not assumed.  So a
store watch is not available, and the answer has to come from the source.

The slot is built in the emitted code as `lis rN,-31954` (the emitted literal is
-2094137344) followed by `addi r3/r4/r5...,rN,25604`.  Finding every function that
emits that pair, then reading what it does with the pointer, names the writer.

grep cannot be used: these files live under .local/, which is gitignored.
"""
import os
import re
import sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")
DEFINE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = -2094137344;")            # lis rN,-31954
ADDI = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ 25604;")  # addi rN,rN,25604
STORE = re.compile(r"REX_STORE_U32\(")
LOAD = re.compile(r"REX_LOAD_U32\(")


def main():
    hits = []
    for mod in MODS:
        d = os.path.join(GEN, mod)
        if not os.path.isdir(d):
            continue
        for fn in sorted(os.listdir(d)):
            if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
                continue
            p = os.path.join(d, fn)
            with open(p, "r", encoding="latin-1") as fh:
                lines = fh.read().split("\n")
            cur = None
            lis_regs = set()
            for n, L in enumerate(lines, 1):
                m = DEFINE.match(L)
                if m:
                    cur, lis_regs = m.group(1), set()
                m = LIS.search(L)
                if m:
                    lis_regs.add(m.group(1))
                m = ADDI.search(L)
                if m and m.group(2) in lis_regs:
                    reg = m.group(1)
                    # look ahead a few lines for a store through this register
                    ctx = "\n".join(lines[n - 1:n + 6])
                    stores = [x for x in lines[n - 1:n + 6] if STORE.search(x) and ("r" + reg) in x]
                    loads = [x for x in lines[n - 1:n + 6] if LOAD.search(x) and ("r" + reg) in x]
                    hits.append((mod, fn, n, cur, reg,
                                 "STORE" if stores else ("READ" if loads else "pass-arg")))
    print("references to 0x832E6404 (lis -31954 + addi +25604): %d" % len(hits))
    for mod, fn, n, cur, reg, how in hits:
        print("  %-8s %s:%-7d %-14s r%s  %s" % (mod, fn, n, cur, reg, how))
    return 0


if __name__ == "__main__":
    sys.exit(main())
