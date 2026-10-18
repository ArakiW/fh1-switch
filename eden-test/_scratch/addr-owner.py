"""Resolve a list of guest addresses to owning symbols, and say whether each one lies
inside a named function's body (not merely at one of its registered entry points).

Why the second part: a multi-entry function like sub_8255AE10 is registered at
0x8255AE10/28/34/48/50/58/68, so a RETURN ADDRESS such as 0x8255AEE4 has no
SetFunction row at all. A lookup that only consults the registration table would
report it as unknown, which reads exactly like "this address is not code we know".
The body extent has to come from the DEFINE_REX_FUNC span in the generated sources.

grep cannot be used: the sources live under .local/, which is gitignored.
"""
import os
import re
import sys

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
MODS = ("default", "xmedia", "speech")
DEFINE = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)")


def reg_index():
    byaddr, names = {}, {}
    reg = os.path.join(GEN, "default", "pinyon_shift_register.cpp")
    sf = re.compile(r"SetFunction\(\s*0x([0-9A-Fa-f]+)\s*,\s*(sub_[0-9A-Fa-f]+)\s*\)")
    with open(reg, "r", encoding="latin-1") as fh:
        for line in fh:
            m = sf.search(line)
            if m:
                a = int(m.group(1), 16)
                n = m.group(2)
                byaddr.setdefault(a, set()).add(n)
                names[n] = a
    return byaddr, names


def build_spans():
    """name -> (lo, hi, file) using the DEFINE_REX_FUNC .. closing-brace extent."""
    spans = {}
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
            lines = data.split("\n")
            for i, L in enumerate(lines):
                m = DEFINE.match(L)
                if not m:
                    continue
                name = m.group(1)
                if name in spans:
                    continue
                depth, began = 0, False
                end = i
                for j in range(i, len(lines)):
                    for ch in lines[j]:
                        if ch == "{":
                            depth += 1
                            began = True
                        elif ch == "}":
                            depth -= 1
                    if began and depth <= 0:
                        end = j
                        break
                spans[name] = (mod, fn, i + 1, end + 1)
    return spans


# first entry address per name, filled by the caller
def main():
    addrs = []
    for a in sys.argv[1:]:
        addrs.append(int(a, 16))
    if not addrs:
        print(__doc__)
        return 2

    byaddr, names = reg_index()
    spans = build_spans()

    # body extent in guest address space is unknown without an address->line map,
    # so approximate with the ORDERED entry points: a function's body spans from its
    # lowest registered entry to the next function's lowest registered entry.
    ordered = sorted(names.items(), key=lambda kv: kv[1])
    lo_to_name = {}
    for i, (n, a) in enumerate(ordered):
        hi = ordered[i + 1][1] if i + 1 < len(ordered) else a + 0x10000
        lo_to_name[n] = (a, hi)

    print("%-10s %-16s %s" % ("addr", "registered as", "inside body of (entry..next entry)"))
    for a in addrs:
        exact = byaddr.get(a)
        owner = None
        for n, (lo, hi) in lo_to_name.items():
            if lo <= a < hi:
                if owner is None or lo > owner[1][0]:
                    owner = (n, (lo, hi))
        print("%08X  %-16s %s" % (
            a, ",".join(sorted(exact)) if exact else "-",
            ("%s  [%08X..%08X)" % (owner[0], owner[1][0], owner[1][1])) if owner
            else "no function body covers it"))
    return 0


if __name__ == "__main__":
    sys.exit(main())
