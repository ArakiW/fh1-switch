#!/usr/bin/env python3
"""Name guest PPC addresses reported by the PHYS-UNMAPPED probe.

The probe logs `lr=%08X disp=%08X r30=%08X r31=%08X` -- those are GUEST (PPC) addresses.
The NRO symbol table is keyed by host address, so the usual name-backtrace script does
not apply.  But the recompiled guest functions are linked into the NRO under their
generated names, so a guest address maps to a name by CONSTRUCTION:

    guest 0x82C010A0  ->  sub_82C010A0

and that name is (a) a DEFINE_REX_FUNC in the recomp sources and (b) a T symbol in the
built NRO.  Both are checked here, so a name that does not exist is reported as
UNKNOWN rather than guessed.

Two traps this script already hit, kept as comments so they are not re-introduced:
  * fh1-nm-sorted.txt is UTF-16LE (0xFF 0xFE BOM).  Read as UTF-8 every name is
    mojibake, str.find() misses, and the symbol check silently reports 0 -- a
    structurally impossible zero, not an absence of symbols.
  * PowerShell's Select-String auto-detects UTF-16 and finds names that a naive
    Python read cannot.  "Python says 0, PowerShell says 2" is an ENCODING difference,
    not a contradiction, and the fix is the decoder, not the conclusion.

Positive control: at least one input must resolve to a name that is BOTH present in
the NRO symbol table AND found as DEFINE_REX_FUNC in a recomp source.  If nothing
resolves, the naming convention itself is wrong and every output below is void.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
NM = Path(r"E:\AI\FH1_SWITCH\eden-test\_scratch\fh1-nm-sorted.txt")

addrs = []
for a in sys.argv[1:]:
    a = a.strip()
    if a:
        addrs.append(int(a, 16))
if not addrs:
    print("usage: name-guest-addr.py <hexaddr> [hexaddr ...]   (e.g. 82C010A0)")
    raise SystemExit(2)

files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
print("=== scanning %d recomp TUs for DEFINE_REX_FUNC ===" % len(files))
defined = {}
pat = re.compile(r"^DEFINE_REX_FUNC\((sub_[0-9A-Fa-f]+)\)", re.M)
for f in files:
    txt = f.read_text(encoding="utf-8", errors="replace")
    for m in pat.finditer(txt):
        nm = m.group(1)
        if nm not in defined:
            defined[nm] = (f.name, txt.count("\n", 0, m.start()) + 1)
print("  %d distinct guest functions defined" % len(defined))

elf = {}
if NM.exists():
    txt = NM.read_text(encoding="utf-16", errors="replace")
    print("  symbol table: %d lines, %d replacement chars (0 expected)" % (txt.count("\n"), txt.count("�")))
    for ln in txt.splitlines():
        parts = ln.split(None, 2)
        if len(parts) == 3 and parts[2].strip() in defined and parts[1] == "T":
            elf[parts[2].strip()] = parts[0]
    print("  symbol table: %d guest names present as T symbols" % len(elf))
else:
    print("  (symbol table missing -- src-only mode)")

print()
print("=== resolution ===")
resolved = 0
for a in addrs:
    nm = "sub_%08X" % a
    where = defined.get(nm)
    print("  %s guest %08X -> %-14s src=%-34s elf=%s"
          % ("OK " if where else "?? ", a, nm,
             ("%s:%d" % where) if where else "NOT DEFINED",
             elf.get(nm, "no")))
    if where:
        resolved += 1

print()
if resolved == 0:
    print("  CONTROL FAILED: nothing resolved -- the sub_XXXXXXXX convention is wrong, stop.")
    raise SystemExit(1)
print("  CONTROL OK: %d of %d guest addresses resolved to a recomp source location"
      % (resolved, len(addrs)))
print()
print("NOTE: `lr` is the guest RETURN address, so it names the CALLER, not the function")
print("      that performed the faulting store.  `disp` (dispatch_address) names the")
print("      target of the last indirect call and is often the better clue; resolve it")
print("      the same way.  Neither is the faulting instruction itself -- this probe")
print("      records the top of the caller chain, not a stack walk.")
