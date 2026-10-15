#!/usr/bin/env python3
"""
Reproduce FunctionDispatcher::InitializeFunctionTable's overlap arithmetic
(function_dispatcher.cpp:198-213) for the main title plus the two facades.

The check at line 204 is:
    if (image_base < existing_table_end && new_table_end > existing.image_base) -> reject
    if (code_base  < existing_code_end  && new_code_end  > existing.code_base)  -> reject

where for each module:
    table_base = image_base + image_size
    table_size = (code_size + kThunkReserveSize) * 2
    table_end  = image_base + image_size + table_size
    code_end   = code_base + code_size + kThunkReserveSize

kThunkReserveSize = 0x10000 (function_dispatcher.h:78)
"""
import sys

K_THUNK_RESERVE = 0x10000

# Layouts from each module's generated pinyon_shift_pch.h.
MODULES = [
    ("default", 0x82000000, 0x1620000, 0x823E0000, 0xE0F59C),
    ("xmedia",  0x88000000, 0x2B0000,  0x88050000, 0x1F873C),
    ("speech",  0x89000000, 0x240000,  0x890A0000, 0x166C40),
]

# The main title's table_base/size are confirmed by the real trace log:
#   "Initializing function table at 83620000, size 01C3EB38 ..."
# so this model reproduces observed behaviour, not a guess.
LOGGED = {"default": (0x83620000, 0x01C3EB38)}


def extents(name, image_base, image_size, code_base, code_size):
    table_base = image_base + image_size
    table_size = (code_size + K_THUNK_RESERVE) * 2
    return {
        "name": name,
        "image_base": image_base,
        "image_size": image_size,
        "code_base": code_base,
        "code_size": code_size,
        "table_base": table_base,
        "table_size": table_size,
        "table_end": image_base + image_size + table_size,
        "code_end": code_base + code_size + K_THUNK_RESERVE,
    }


def overlap(new, old):
    """Exactly the two conditions at function_dispatcher.cpp:204 and :209."""
    img = new["image_base"] < old["table_end"] and new["table_end"] > old["image_base"]
    code = new["code_base"] < old["code_end"] and new["code_end"] > old["code_base"]
    return img, code


def hx(v):
    return "0x%08X" % v


def main():
    exts = [extents(*m) for m in MODULES]

    print("=== per-module extents (kThunkReserveSize = 0x%X) ===" % K_THUNK_RESERVE)
    print("%-8s %-12s %-12s %-12s %-12s %-12s" %
          ("module", "image_base", "image_end", "table_base", "table_end", "code_end"))
    for e in exts:
        print("%-8s %-12s %-12s %-12s %-12s %-12s" % (
            e["name"], hx(e["image_base"]), hx(e["image_base"] + e["image_size"]),
            hx(e["table_base"]), hx(e["table_end"]), hx(e["code_end"])))
        logged = LOGGED.get(e["name"])
        if logged:
            ok = logged == (e["table_base"], e["table_size"])
            print("         trace log says table_base=%s size=%s  -> model %s"
                  % (hx(logged[0]), hx(logged[1]), "MATCHES" if ok else "DISAGREES"))

    entry = exts[0]
    print("")
    print("=== registering each facade against the already-loaded main table ===")
    rejected = []
    for e in exts[1:]:
        img_ov, code_ov = overlap(e, entry)
        verdict = "REJECTED" if (img_ov or code_ov) else "accepted"
        print("%-8s image/table overlap = %-5s  code overlap = %-5s  -> %s"
              % (e["name"], img_ov, code_ov, verdict))
        if img_ov:
            print("         main table spans %s..%s" % (hx(entry["table_base"]), hx(entry["table_end"])))
            print("         %s image spans %s..%s (table %s..%s)"
                  % (e["name"], hx(e["image_base"]), hx(e["image_base"] + e["image_size"]),
                     hx(e["table_base"]), hx(e["table_end"])))
        if img_ov or code_ov:
            rejected.append(e["name"])

    # Where would the facades have to sit to avoid the main table entirely?
    print("")
    if rejected:
        print("=== consequence ===")
        print("InitializeFunctionTable returns false for: %s" % ", ".join(rejected))
        print("LoadUserModule then logs 'InitializeFunctionTable failed for module ...'")
        print("and rolls the load back -> the guest sees a failed module load.")
        print("")
        print("The main title's 2-bytes-per-code-byte table is %.1f MiB and sprawls"
              % (entry["table_size"] / 1048576.0))
        print("from %s to %s, swallowing the whole 0x88-0x8F band where both"
              % (hx(entry["table_base"]), hx(entry["table_end"])))
        print("facades are loaded. Their IMAGE bases are disjoint; their TABLE extents are not.")
    return 1 if rejected else 0


if __name__ == "__main__":
    sys.exit(main())
