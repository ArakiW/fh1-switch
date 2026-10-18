"""Where are the 4 call sites of sub_82465EC0 (the NtWaitForSingleObjectEx retry loop)?

Why: fnw57 established that 4 threads park at lr=82465EF8, which is inside
sub_82465EC0, and sub_82465EC0's entry count is exactly 4.  `lr` is set by the LAST
`bl` executed, so it says nothing about the CALLER -- a thread that reached
sub_82465EC0 through an indirect call from deep inside sub_824843E8 would look
identical to one that got there directly from the main init path.  That mistake is
what made "the sub_8255AE10 thread is not in the snapshot" look proven when it is
not.

So: find the literal `bl 0x82465ec0` sites (there are said to be 4), report which
DEFINE_REX_FUNC body each one is in, and then check whether any of those owning
functions is inside sub_824843E8's direct-callee set.

grep cannot be used here: these files live under .local/ which is gitignored, so
the search tool silently skips the whole tree and returns zero (see the recorded
lesson). This walks the tree with os.walk instead.
"""
import os
import re
import sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")

TARGETS = ("sub_82465EC0", "sub_824843E8")
DEFINE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")
# "// bl 0x82465ec0"  /  "// b 0x82465ec0"  and any other bl mentioning it
BL = re.compile(r"^\s*//\s*(?:bl|b|blrl|bctrl)\s+0x([0-9a-f]+)\s*$")


def scan(hexaddr):
    """Every direct branch to hexaddr, with the enclosing DEFINE_REX_FUNC name."""
    pat = re.compile(r"//\s*(?:bl|b|blrl|bctrl)\s+0x" + hexaddr + r"\b")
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
                cur = None
                for n, line in enumerate(fh, 1):
                    m = DEFINE.match(line)
                    if m:
                        cur = m.group(1)
                    if pat.search(line):
                        hits.append((mod, fn, n, cur, line.strip()))
    return hits


def direct_callees(name):
    """The `bl`-style callees of one DEFINE_REX_FUNC body."""
    idx = os.path.join(GEN, "default")
    pat = re.compile(r"DEFINE_REX_FUNC\(%s\)" % re.escape(name))
    out = set()
    for mod in MODS:
        d = os.path.join(GEN, mod)
        if not os.path.isdir(d):
            continue
        for fn in sorted(os.listdir(d)):
            if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
                continue
            p = os.path.join(d, fn)
            with open(p, "r", encoding="latin-1") as fh:
                data = fh.read()
            m = pat.search(data)
            if not m:
                continue
            lines = data.split("\n")
            depth, began = 0, False
            for L in lines[m.start() and 0 or 0:]:
                break
            for i in range(data.count("\n", 0, m.start()) + 1, len(lines)):
                L = lines[i]
                for ch in L:
                    if ch == "{":
                        depth += 1
                        began = True
                    elif ch == "}":
                        depth -= 1
                mm = BL.match(L)
                if mm:
                    # resolve via the register table is expensive here; keep the
                    # numeric target and match it against SetFunction later
                    out.add(mm.group(1))
                if began and depth <= 0:
                    break
    return out


def main():
    # target is a hex address with no leading 0x; default is sub_82465EC0
    hexaddr = (sys.argv[1] if len(sys.argv) > 1 else "82465ec0").lower()
    print("=== direct branches to 0x%s ===" % hexaddr.upper())
    hits = scan(hexaddr)
    if not hits:
        print("  ZERO direct branch sites found.")
        print("  NOTE: a zero here is only meaningful if the search actually walked")
        print("  the tree -- this script prints the file count it visited below.")
    owners = {}
    for mod, fn, n, cur, line in hits:
        print("  %-8s %s:%-7d inside %-14s  %s" % (mod, fn, n, cur, line))
        owners.setdefault(cur, []).append(fn)

    visited = 0
    for mod in MODS:
        d = os.path.join(GEN, mod)
        if os.path.isdir(d):
            visited += sum(1 for f in os.listdir(d)
                           if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
    print("  (files actually walked: %d)" % visited)
    print()
    print("=== owning functions ===")
    for o, fs in owners.items():
        print("  %-14s %d site(s)  in %s" % (o, len(fs), ",".join(sorted(set(fs)))))

    print()
    print("=== is any owner a DIRECT callee of sub_824843E8 ? ===")
    # map address -> name using the register table, then intersect
    reg = os.path.join(GEN, "default", "pinyon_shift_register.cpp")
    byaddr = {}
    sf = re.compile(r"SetFunction\(\s*0x([0-9A-Fa-f]+)\s*,\s*(sub_[0-9A-Fa-f]+)\s*\)")
    with open(reg, "r", encoding="latin-1") as fh:
        for line in fh:
            m = sf.search(line)
            if m:
                byaddr[m.group(1).lower()] = m.group(2)
    sub_callees = {byaddr.get(a.lower(), "?" + a) for a in direct_callees("sub_824843E8")}
    print("  sub_824843E8 direct callees resolved: %d" % len(sub_callees))
    for o in owners:
        hit = o in sub_callees
        print("  %-14s -> %s" % (o, "IS a direct callee of sub_824843E8" if hit
                                 else "NOT a direct callee"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
