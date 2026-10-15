#!/usr/bin/env python3
"""Name the NRO functions under the addresses in Eden's guest backtrace.

Eden's module table gives, for each address it saw, a runtime Address, an
Original Address and an Offset.  The ELF is linked at VMA 0, so Offset IS the ELF
vaddr -- no relocation maths needed:

    fh1-switch  0000007101023F38  Original 00000000815B5F38  Offset 0000000001023F38
                                                 runtime ^     ELF vaddr ^

The symbol dump is read once and binary-searched, because it is 16 MB / ~1.5 M lines
and a linear scan per address would be silly.
"""
import bisect
import re
import sys
from pathlib import Path

NM = Path(r"E:\AI\FH1_SWITCH\eden-test\_scratch\fh1-nm-sorted.txt")
LOG = Path(sys.argv[1]) if len(sys.argv) > 1 else None
ELF = r"E:\AI\FH1_SWITCH\out\fh1-trace\fh1-switch.elf"
LLVM_NM = r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\toolchain\llvm-20.1.8\bin\llvm-nm.exe"

# The first dump of this table was made with PowerShell's `>`, which in 5.1 redirects
# as UTF-16LE; Python then read it as utf-8 and found 0 symbols.  Detect that and
# re-dump from Python, which writes UTF-8 and does not depend on the shell.
def symbol_count(path):
    if not path.exists():
        return 0
    head = path.read_bytes()[:4]
    enc = "utf-16" if head[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8"
    pat = re.compile(r"^([0-9a-fA-F]+)\s+\S\s+(.+)$")
    n = 0
    with path.open("r", encoding=enc, errors="replace") as fh:
        for line in fh:
            if pat.match(line.rstrip("\n")):
                n += 1
    return n


if symbol_count(NM) == 0:
    import subprocess
    print("symbol table unusable (0 parsed symbols) -- re-dumping as UTF-8 from python")
    out = subprocess.run([LLVM_NM, "--numeric-sort", "--defined-only", ELF],
                         capture_output=True)
    NM.write_bytes(out.stdout)
    print("  re-dumped %d B" % NM.stat().st_size)

addrs, names = [], []
pat = re.compile(r"^([0-9a-fA-F]+)\s+\S\s+(.+)$")
enc = "utf-16" if NM.read_bytes()[:2] in (b"\xff\xfe", b"\xfe\xff") else "utf-8"
with NM.open("r", encoding=enc, errors="replace") as fh:
    for line in fh:
        m = pat.match(line.rstrip("\n"))
        if m:
            addrs.append(int(m.group(1), 16))
            names.append(m.group(2).strip())
print("symbol table: %d defined symbols, %.2f MB" % (len(addrs), NM.stat().st_size / 1e6))
if not addrs:
    print("empty symbol table; dumping with a different flag set is required")
    sys.exit(1)
if addrs != sorted(addrs):
    print("WARNING: dump is not sorted; results may be wrong")

# positive control: _start is at vaddr 0 in this ELF
i = bisect.bisect_right(addrs, 0) - 1
print("positive control at vaddr 0 -> %s (want _start)" % (names[i] if i >= 0 else "<none>"))
print()


def resolve(vaddr):
    """Innermost named symbol containing vaddr: the last one at or below it."""
    i = bisect.bisect_right(addrs, vaddr) - 1
    if i < 0:
        return None
    nxt = addrs[i + 1] if i + 1 < len(addrs) else None
    size = (nxt - addrs[i]) if nxt else None
    return names[i], addrs[i], size


TARGETS = [
    ("R30 / R31 (lr, ctr)", 0x1023F38),
    ("R21",                  0x1024128),
    ("stack addr 1",         0x0FB9834),
    ("stack addr 2",         0x0FBCB98),
    ("R18",                  0x031A9F83),
]

for label, va in TARGETS:
    r = resolve(va)
    if r is None:
        print("  %-20s vaddr %08X -> no symbol at or below" % (label, va))
        continue
    name, base, size = r
    print("  %-20s vaddr %08X -> %-28s +0x%X  (symbol at %08X, next %s)"
          % (label, va, name, va - base, base, ("0x%X" % size) if size else "?"))

# Anything else the backtrace names that lands in the NRO.
if LOG and LOG.exists():
    print()
    print("--- every NRO address named anywhere in the run log ---")
    seen = {}
    for line in LOG.read_text(encoding="utf-8", errors="replace").splitlines():
        m = re.search(r"fh1-switch\s+([0-9A-Fa-f]{16})\s+([0-9A-Fa-f]{16})\s+([0-9A-Fa-f]{16})", line)
        if m:
            off = int(m.group(3), 16)
            if off not in seen:
                r = resolve(off)
                seen[off] = r[0] if r else None
    for off in sorted(seen):
        print("  offset %08X -> %s" % (off, seen[off]))
    print("  (%d distinct NRO addresses)" % len(seen))
