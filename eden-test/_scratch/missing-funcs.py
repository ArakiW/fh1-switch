VOID 2026-10-06 -- DO NOT ACT ON THIS FILE.

The criterion was wrong: every l target was mapped to sub_<ADDR> and looked up in
the DEFINE_REX_FUNC set, so any target bound to a non-sub_ symbol was falsely
reported as missing.  In pinyon_shift_register.cpp all 383 targets DO have
implementations -- 299 are XDK/kernel import thunks (__imp__*, all 0x831Exxxx) and
84 are CRT stubs (__savegprlr_N etc., all 0x82A7xxxx).  0x82A7DE0C == __savegprlr_29.

See docs/FH1-SESSION-2026-10-05-evening.md section 11.
Also note: ripgrep silently skips the 236 large pinyon_shift_recomp.*.cpp files in
directory-level searches; use [System.IO.File]::ReadLines() instead.
#!/usr/bin/env python3
"""Which call targets does the recompiled guest call that have NO compiled body?

Measured motivation (2026-10-06): the guest's last executed instruction, before it
stopped running recompiled code entirely for the remainder of a 300 s run, was

    sub_82CBCC58:  // bl 0x82a7de0c
                   __savegprlr_29(ctx, base);      <- final PC sample

and `sub_82A7DE0C` has no DEFINE_REX_FUNC anywhere.  So the question is not
"which one is broken" but "how many are there", because 0x82A7xxxx was already
flagged in-tree as a wild-pointer region that Count() never even counted.

Method: harvest every `// bl 0x<addr>` and `// bctrl`-style literal target from the
recompiled TUs, collect every `DEFINE_REX_FUNC(<name>)`, and report the targets
that are called but never defined.

Usage: python missing-funcs.py [generated/default-dir]
"""
import os
import re
import sys
import collections

GEN = sys.argv[1] if len(sys.argv) > 1 else \
    r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default"

# ONLY `bl` counts.  A first pass used `b[a-z]{1,3}`, which also matched `beq` /
# `blt` / `ba` -- and those branch to LOCAL LABELS inside the same function
# (e.g. sub_82C002F0's `// blt cr6,0x82c00304`), not to another function.
# Counting them inflated the missing count to 69,588, which is meaningless.
# `bl` is the only PPC mnemonic that is a call to an address in another function.
call_re = re.compile(r"//\s*bl\s+0x([0-9a-fA-F]{6,8})\b")
def_re = re.compile(r"DEFINE_REX_FUNC\((\w+)\)")

defined = set()
calls = collections.Counter()          # addr -> call-site count
callers = collections.defaultdict(set)  # addr -> {containing function}

current_fn = None
files = sorted(f for f in os.listdir(GEN) if f.endswith(".cpp"))
for fn in files:
    path = os.path.join(GEN, fn)
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            for line in f:
                m = def_re.search(line)
                if m:
                    current_fn = m.group(1)
                    defined.add(current_fn)
                    continue
                for c in call_re.finditer(line):
                    addr = c.group(1).lower().lstrip("0") or "0"
                    calls[addr] += 1
                    if current_fn:
                        callers[addr].add(current_fn)
    except OSError:
        pass

# The emitted symbol name for an address is sub_<addr uppercase>.
missing = {}
for addr, n in calls.items():
    name = "sub_%s" % addr.upper()
    if name not in defined:
        missing[addr] = n

print("=" * 74)
print("recompiled TUs scanned : %d" % len(files))
print("DEFINE_REX_FUNC total  : %d" % len(defined))
print("distinct call targets  : %d" % len(calls))
print("targets with NO body   : %d" % len(missing))
print("=" * 74)
if not missing:
    print("Every literal branch target has a compiled body.")
    sys.exit(0)

print()
print("%-12s %8s  %s" % ("target", "sites", "called from (up to 4)"))
print("-" * 74)
for addr, n in sorted(missing.items(), key=lambda kv: -kv[1])[:60]:
    who = ", ".join(sorted(callers[addr])[:4])
    print("%-12s %8d  %s" % ("0x" + addr.upper(), n, who))
if len(missing) > 60:
    print("... and %d more" % (len(missing) - 60))

print()
print("by 64 KiB region:")
region = collections.Counter(int(a, 16) >> 16 for a in missing)
for k in sorted(region, key=lambda x: -region[x])[:20]:
    print("  0x%08X..0x%08X  %d targets" % (k << 16, (k << 16) + 0xFFFF, region[k]))
