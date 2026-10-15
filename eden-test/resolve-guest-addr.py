#!/usr/bin/env python3
"""
Resolve a guest address to the recompiled function that contains it.

The thread dump shows every surviving guest thread parked at the same LR
(0x82465EF8), which is inside the title image 0x82000000-0x83620000. The
title's own dispatch table maps guest addresses to host symbols, so the answer
is a lookup, not a rebuild.

Reads:
  stage/ppc_func_mappings.bin   compact {u32 guest, u32 ordinal} + 16 B header
  stage/kHostTable.cpp          namespace fh1_extdata { ::PPCFunc* kHostTable[] = {...} }

Usage: python resolve-guest-addr.py 0x82465EF8 [more addresses ...]
"""
import re
import struct
import sys
from pathlib import Path

STAGE = Path(r"E:\AI\FH1_SWITCH\projects\nro-slimming\stage")
BLOB = STAGE / "ppc_func_mappings.bin"
TABLE = STAGE / "kHostTable.cpp"
K_MAGIC = 0x31314846


def load_table():
    """ordinal -> host symbol name, in the order gen_ppc_data wrote them."""
    names = []
    row = re.compile(r"^\s+(\w+),\s*//\s*\[\d+\]\s*$")
    for line in TABLE.read_text(encoding="utf-8", errors="replace").splitlines():
        m = row.match(line)
        if m:
            names.append(m.group(1))
    return names


def load_entries():
    raw = BLOB.read_bytes()
    magic, version, count, _res = struct.unpack_from("<IIII", raw, 0)
    if magic != K_MAGIC:
        raise SystemExit(f"bad magic 0x{magic:08X}, want 0x{K_MAGIC:08X}")
    if len(raw) != 16 + count * 8:
        raise SystemExit(f"size mismatch: {len(raw)} != {16 + count * 8}")
    return version, count, raw[16:]


def main(argv):
    if len(argv) < 2:
        raise SystemExit(__doc__.strip())
    names = load_table()
    version, count, payload = load_entries()
    print(f"blob: version={version} entries={count}  host table={len(names)} symbols")
    if len(names) != count:
        print("  NOTE: table length != entry count; ordinals may not line up")
    print()

    for arg in argv[1:]:
        addr = int(arg, 0)
        print(f"=== guest {addr:#010x} ===")
        # Exact hit first.
        exact = None
        for i in range(count):
            guest, ordinal = struct.unpack_from("<II", payload, i * 8)
            if guest == addr:
                exact = (i, ordinal)
                break
        if exact:
            i, ordinal = exact
            sym = names[ordinal] if ordinal < len(names) else "<ordinal out of range>"
            print(f"  EXACT match: entry[{i}] ordinal={ordinal} host={sym}")
            continue

        # Otherwise the containing function is the highest entry <= addr.
        best = None
        for i in range(count):
            guest, ordinal = struct.unpack_from("<II", payload, i * 8)
            if guest <= addr and (best is None or guest > best[0]):
                best = (guest, ordinal, i)
        if best is None:
            print("  no entry at or below this address (below code base?)")
            continue
        guest, ordinal, i = best
        sym = names[ordinal] if ordinal < len(names) else "<ordinal out of range>"
        print(f"  containing: entry[{i}] guest={guest:#010x} +{addr - guest:#x} host={sym}")
        # A function is an address range, so report the next entry too.
        if i + 1 < count:
            nxt, _no = struct.unpack_from("<II", payload, (i + 1) * 8)
            print(f"  next entry : {nxt:#010x}  (function spans {nxt - guest:#x} bytes)")
        else:
            print("  next entry : (none - last entry in the table)")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
