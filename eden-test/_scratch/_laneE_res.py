# -*- coding: utf-8 -*-
import os,re,json
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
ADDR=re.compile(r"^\s*registrar->SetFunction\((0x[0-9A-Fa-f]+),\s*(sub_[0-9A-Fa-f]+)\)")
addr2name={}; name2addrs={}
for line in open(os.path.join(BASE,"pinyon_shift_register.cpp"),encoding="utf-8",errors="replace"):
    m=ADDR.match(line)
    if m:
        a=int(m.group(1),16); nm=m.group(2)
        addr2name[a]=nm; name2addrs.setdefault(nm,[]).append(a)
json.dump(name2addrs,open(r"E:/AI/FH1_SWITCH/eden-test/_scratch/_name2addrs.json","w"))
for t in ["sub_82474F98","sub_82A6DC60","sub_82A74820","sub_82A746F8","sub_82465EC0",
          "sub_82A6C940","sub_82AED388","sub_82C204B8","sub_82A65D38","sub_82CC6478",
          "sub_82CBB520","sub_82CC6250","sub_82A7C200","sub_82465EB8"]:
    if t in name2addrs: print("  %-14s n=%d addrs=%s"%(t,len(name2addrs[t]),[hex(a) for a in sorted(name2addrs[t])]))
    else: print("  %-14s NOT REGISTERED"%t)
