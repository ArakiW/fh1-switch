import re
from pathlib import Path
F = Path(r"E:\AI\FH1_SWITCH\eden-test\runs\gfx-20261005-225442\fh1_call_census.log")
txt = F.read_text(errors="replace")
blocks = txt.split("PC-SAMPLE entries=")
allfns = []
for b in blocks[1:]:
    allfns += re.findall(r"i=\d+\s+fn=(\S+)", b)
print("PC samples accumulated across all 89 heartbeats:", len(allfns))
print("distinct guest fns ever sampled on a PC:", len(set(allfns)))
probes = ["sub_82A74820","sub_82A73840","sub_82A746F8","sub_82A75328","sub_82410630",
          "sub_8240A9D8","sub_82A7A280","sub_82DCEC28","sub_829FD808","sub_829EE7B8"]
for p in probes:
    n = allfns.count(p)
    print("   %-16s PC-samples=%-5d %s" % (p, n, "" if n else "<== NEVER ON ANY PC"))
