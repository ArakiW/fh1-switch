#!/usr/bin/env python3
# blob_report.py -- decode and sanity-check a ppc_func_mappings blob emitted by
# gen_ppc_data.cpp, and answer "is this guest address in it, and at what
# ordinal?".
#
#   blob_report.py <blob.bin> <REX_CODE_BASE> <REX_CODE_SIZE> [probe_hex ...]
#
# Blob layout (see gen_ppc_data.cpp):
#   header 16 B : { u32 magic 0x31314846, u32 version, u32 entry_count, u32 reserved }
#   payload     : entry_count * 8 B of { u32 guest, u32 ordinal }
#
# 8 B, not 12. `struct Entry { uint32_t guest; uint32_t ordinal; }` is two u32
# and nothing else, so sizeof(Entry) == 8. This is confirmed against the
# EXISTING main-title blob, which is the ground truth the runtime loader
# already parses:
#   ppc_func_mappings.bin  3356208 B, entry_count 419524
#   (3356208 - 16) / 419524 == 8 exactly; /12 is not even an integer.
# Do not "fix" this to 12 without changing the runtime reader too.
#
# The file is read with explicit little-endian unpacking rather than struct
# format, so it works identically on the host and inside the container.
import struct
import sys

MAGIC = 0x31314846
ENTRY_SIZE = 8


def main() -> int:
    # --minmax is the machine-readable form used by build-facades.sh's results
    # table: prints exactly "0xMIN 0xMAX COUNT" and nothing else.
    if len(sys.argv) >= 3 and sys.argv[1] == "--minmax":
        with open(sys.argv[2], "rb") as fh:
            data = fh.read()
        n = struct.unpack_from("<I", data, 8)[0]
        g = [struct.unpack_from("<I", data, 16 + i * ENTRY_SIZE)[0] for i in range(n)]
        print("0x%08X 0x%08X %d" % (min(g), max(g), n))
        return 0

    if len(sys.argv) < 4:
        sys.stderr.write(
            "usage: blob_report.py <blob.bin> <REX_CODE_BASE> <REX_CODE_SIZE>"
            " [probe_hex ...]\n")
        return 1
    path = sys.argv[1]
    code_base = int(sys.argv[2], 0)
    code_size = int(sys.argv[3], 0)
    probes = [int(p, 0) for p in sys.argv[4:]]

    with open(path, "rb") as fh:
        data = fh.read()

    if len(data) < 16:
        sys.stderr.write("%s: shorter than a header (%d B)\n" % (path, len(data)))
        return 2
    magic, version, count, reserved = struct.unpack_from("<4I", data, 0)
    payload = len(data) - 16
    print("blob            : %s" % path)
    print("size            : %d B (16 B header + %d B payload)" % (len(data), payload))
    print("magic           : 0x%08X %s" % (magic, "OK" if magic == MAGIC else "BAD"))
    print("version         : %d" % version)
    print("entry_count     : %d" % count)
    print("reserved        : %d" % reserved)
    print("payload expected: %d B  actual %d B  %s"
          % (count * ENTRY_SIZE, payload,
             "OK" if count * ENTRY_SIZE == payload else "MISMATCH"))

    guests = []
    ordinals = []
    for i in range(count):
        g, o = struct.unpack_from("<2I", data, 16 + i * ENTRY_SIZE)
        guests.append(g)
        ordinals.append(o)

    lo = min(guests) if guests else 0
    hi = max(guests) if guests else 0
    code_hi = code_base + code_size
    inside = sum(1 for g in guests if code_base <= g < code_hi)
    print("guest range     : 0x%08X .. 0x%08X" % (lo, hi))
    print("REX_CODE range  : 0x%08X .. 0x%08X (base+size)" % (code_base, code_hi - 4))
    print("in code range   : %d / %d  (%.2f%%)"
          % (inside, count, 100.0 * inside / count if count else 0.0))
    print("sorted ascending: %s"
          % ("yes" if all(guests[i] <= guests[i + 1] for i in range(len(guests) - 1))
             else "NO -- table is not in ascending guest order"))
    if ordinals:
        print("ordinal range   : %d .. %d" % (min(ordinals), max(ordinals)))

    rc = 0
    for p in probes:
        hit = [i for i, g in enumerate(guests) if g == p]
        if hit:
            i = hit[0]
            print("probe 0x%08X   : PRESENT at entry index %d, ordinal %u"
                  % (p, i, ordinals[i]))
        else:
            print("probe 0x%08X   : ABSENT" % p)
            rc = 4
    return rc


if __name__ == "__main__":
    sys.exit(main())
