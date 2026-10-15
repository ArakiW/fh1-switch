import os, struct
p = os.environ["XEX"]
d = open(p, "rb").read()
print("read %.1f MB" % (len(d)/1048576.0))
targets = {
 "sub_82A74820": 0x82A74820,
 "sub_82A746F8": 0x82A746F8,
 "sub_82A7A280": 0x82A7A280,
 "sub_82465EC0": 0x82465EC0,
 "sub_82CC6478": 0x82CC6478,
}
for name, v in targets.items():
    be = struct.pack(">I", v)
    hits = []
    i = d.find(be)
    while i >= 0 and len(hits) < 12:
        hits.append(i)
        i = d.find(be, i+1)
    print("%-14s 0x%08X  big-endian hits: %s" % (name, v, hits if hits else "NONE"))
