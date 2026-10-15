import os, struct
files = [
 r"E:/AI/FH1_SWITCH/projects/nro-slimming/stage/kHostTable.cpp",
 r"E:/AI/FH1_SWITCH/projects/nro-slimming/stage/ppc_func_mappings.bin",
]
targets = {
 "sub_82A74820": 0x82A74820,
 "sub_82A746F8": 0x82A746F8,
 "sub_82A7A280": 0x82A7A280,
 "sub_82465EC0": 0x82465EC0,
}
# positive control: a symbol we KNOW is referenced heavily
control = {"sub_82CC6478": 0x82CC6478, "sub_8240A2F0": 0x8240A2F0}
for p in files:
    if not os.path.exists(p):
        print("MISSING", p); continue
    d = open(p, "rb").read()
    print("== %s  (%.1f MB)" % (os.path.basename(p), len(d)/1048576.0))
    for name, v in list(targets.items()):
        be = struct.pack(">I", v); n = d.count(be)
        le = struct.pack("<I", v); m = d.count(le)
        txt = name.encode()
        t = d.count(txt)
        print("   %-14s BE=%-4d LE=%-4d ascii=%d" % (name, n, m, t))
    for name, v in list(control.items())[:1]:
        be = struct.pack(">I", v)
        print("   [control] %-8s BE=%d  (must be >0)" % (name, d.count(be)))
    print()
