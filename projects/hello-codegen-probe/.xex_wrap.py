import struct
e = open("/work/projects/hello-codegen-probe/build/hello.elf", "rb").read()
h = 4096
o = open("/work/projects/hello-codegen-probe/build/default.xex", "wb")
# ReXGlue's XEX loader reads the magic as big-endian uint32_t:
#   be<memory::fourcc_t> magic;  (see user_module.cpp:135)
# make_fourcc("XEX2") = 0x58455832. As big-endian, that is bytes
# 0x58 0x45 0x58 0x32 (the literal ASCII "XEX2"). We use struct
# ">I" (big-endian) to write the 32-bit value such that on-disk
# bytes are the right order.
o.write(struct.pack(">I", 0x58455832))   # XEX2 magic (big-endian on disk)
o.write(struct.pack("<I", 0))             # module_flags (LE)
o.write(struct.pack("<I", 0))             # header_size placeholder
o.write(struct.pack("<I", 0x10))          # sec_info offset
o.write(struct.pack("<I", 1))             # exe_module_count
o.write(struct.pack("<I", h))             # body start
o.write(b"\x00" * (h - 24))
o.write(e)
o.close()
print(f"wrote {h + len(e)} bytes")