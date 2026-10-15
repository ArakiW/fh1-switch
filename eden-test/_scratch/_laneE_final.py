# -*- coding: utf-8 -*-
import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TUS=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
pat=re.compile(r"(82A74820|82A748A0|82A748AC|82A748D4|82A748E4)",re.I)
print("### all occurrences of sub_82A74820 entry addrs anywhere in the 233 TUs:")
for t in TUS:
    with open(os.path.join(BASE,t),encoding="utf-8",errors="replace") as f:
        for i,l in enumerate(f,1):
            if pat.search(l): print("   %s:%d: %s"%(t,i,l.strip()[:120]))
print()
print("### same in register.cpp:")
for i,l in enumerate(open(os.path.join(BASE,"pinyon_shift_register.cpp"),encoding="utf-8",errors="replace"),1):
    if pat.search(l): print("   register.cpp:%d: %s"%(i,l.strip()))
