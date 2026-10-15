import os, struct

P = r"E:/AI/FH1_SWITCH/.local/game/base2/default.xex"
d = open(P, "rb").read()
print("size:", len(d))
print("first 64 B:", d[:64].hex())
print("ascii     :", "".join(chr(c) if 32 <= c < 127 else "." for c in d[:64]))

i = d.find(b"XENO")
print("XENO at:", hex(i) if i >= 0 else None)
j = d.find(b"PE\0\0")
print("PE\\0\\0 at:", hex(j) if j >= 0 else None)

# XEX layout: 'XENO' magic, then 0x104 = offset to PE header (absolute file offset)
if i >= 0:
    pe_off = struct.unpack_from("<I", d, i + 0x104)[0]
    print("PE header offset (from XENO base+0x104):", hex(pe_off))
    # XENO also stores SizeOfHeaders / entry / base at fixed spots
    print("dword@0x08:", hex(struct.unpack_from("<I", d, i + 8)[0]))
    print("dword@0x0C:", hex(struct.unpack_from("<I", d, i + 0x0C)[0]))
    print("dword@0x10:", hex(struct.unpack_from("<I", d, i + 0x10)[0]))
    print("dword@0x18:", hex(struct.unpack_from("<I", d, i + 0x18)[0]))
else:
    print("\n-- no XENO. scanning for MZ/PE in first 1MB --")
    for k in range(0, min(len(d), 1 << 20)):
        if d[k:k+2] == b"MZ":
            print("MZ at", hex(k)); break
    print("entropy-ish: first 4KB unique bytes:", len(set(d[:4096])))