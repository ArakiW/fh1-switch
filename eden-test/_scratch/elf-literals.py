import os, struct

ELF = r"E:/AI/FH1_SWITCH/out/fh1-trace/fh1-switch.elf"
d = open(ELF, "rb").read()
print("ELF size: %d B (%.1f MiB)" % (len(d), len(d) / 1048576.0))

TARGETS = [
    (0x82A74820, "job-queue producer        (target)"),
    (0x82A746F8, "drainer thread entry      (target, entries=1)"),
    (0x82A7A280, "other frozen thread       (target, entries=1)"),
    (0x82A73840, "2nd KeSetEvent caller     (target)"),
    (0x82A75328, "CONTROL-A: 5 call sites -> must be PRESENT"),
    (0x82A7E930, "CONTROL-B: data-table only -> may be absent"),
    (0x82A81080, "CONTROL-C: leaf we counted (210160 calls)"),
]

print()
print("searching for 32-bit little-endian literals in the linked image")
print("%-12s %-8s %-8s %-8s  %s" % ("addr", "u32 x1", "u32 x4", "u64 x1", "note"))
for a, note in TARGETS:
    p32 = struct.pack("<I", a)
    p64 = struct.pack("<Q", a)
    n1 = d.count(p32)
    n4 = 0
    i = -1
    # count aligned-ish repeats at stride 4 (a literal-pool array of the same value)
    start = 0
    while True:
        j = d.find(p32, start)
        if j < 0:
            break
        if j % 4 == 0:
            n4 += 1
        start = j + 1
    n64 = d.count(p64)
    print("%08X   %-8d %-8d %-8d  %s" % (a, n1, n4, n64, note))

print()
print("=== sanity: the scan can find a known literal at all ===")
# REX_CODE_BASE / REX_IMAGE_BASE are compile-time constants the build embeds
for a, note in [(0x82000000, "REX_IMAGE_BASE"), (0x823E0000, "REX_CODE_BASE"),
                (0x82CFC648, "sub_82CFC648 (9708 calls)")]:
    p32 = struct.pack("<I", a)
    print("   %08X  u32 occurrences=%-6d  %s" % (a, d.count(p32), note))