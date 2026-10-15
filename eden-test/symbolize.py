#!/usr/bin/env python3
"""Symbolise guest addresses against the pre-elf2nro ELF.

Eden maps the NRO body at base 0, so guest vaddrs equal the ELF's virtual
addresses and can be looked up directly in the symbol table.
"""
import bisect
import subprocess
import sys
from pathlib import Path

LLVM = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\toolchain\llvm-20.1.8\bin")
NM = LLVM / "llvm-nm.exe"
OBJDUMP = LLVM / "llvm-objdump.exe"
ELF = Path(r"E:\AI\FH1_SWITCH\out\fh1-merged\fh1-switch.elf")


def load_symbols():
    out = subprocess.run(
        [str(NM), "-C", "--defined-only", "-n", str(ELF)],
        capture_output=True, text=True, errors="replace",
    ).stdout
    syms = []
    for line in out.splitlines():
        parts = line.split(None, 2)
        if len(parts) == 3 and parts[1] in "tTwWvVdinrbB":
            try:
                syms.append((int(parts[0], 16), parts[1], parts[2].strip()))
            except ValueError:
                pass
    syms.sort()
    return syms


def lookup(syms, addr):
    i = bisect.bisect_right([s[0] for s in syms], addr) - 1
    if i < 0:
        return None
    a, t, n = syms[i]
    return a, t, n, addr - a


def main():
    syms = load_symbols()
    print(f"symbols: {len(syms)}")
    if not syms:
        print("EMPTY SYMBOL TABLE -- check the nm invocation")
        return 1
    print(f"text range: 0x{syms[0][0]:x} .. 0x{syms[-1][0]:x}")

    addrs = []
    for a in sys.argv[1:]:
        addrs.append(int(a, 16) if a.lower().startswith("0x") else int(a))
    if not addrs:
        addrs = [0x80634000]

    for a in addrs:
        r = lookup(syms, a)
        if r:
            base, t, n, off = r
            print(f"0x{a:016x}  ->  0x{base:x} {t} {n}  (+0x{off:x})")
        else:
            print(f"0x{a:016x}  ->  below the first symbol (0x{syms[0][0]:x})")

    # disassemble around the first address
    pc = addrs[0]
    cmd = [str(OBJDUMP), "-d", "--no-show-raw-insn",
           f"--start-address=0x{pc:x}", f"--stop-address=0x{pc + 0x80:x}", str(ELF)]
    r = subprocess.run(cmd, capture_output=True, text=True, errors="replace")
    print("\n---- disassembly at 0x%x ----" % pc)
    print("\n".join(r.stdout.splitlines()[-30:]))
    if r.returncode != 0:
        print("objdump stderr:", r.stderr[:500])
    return 0


if __name__ == "__main__":
    sys.exit(main())
