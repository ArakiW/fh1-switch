import io, os, re
REG = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default/pinyon_shift_register.cpp"
CYCLE = ["sub_8240AC00","sub_8240AA48","sub_8240A9D8","sub_8240ACB0","sub_8240A7E8",
         "sub_82410630","sub_8240A2F0","sub_82C02CB8","sub_824CEE68","sub_824CA238",
         "sub_824C1608","sub_82E4DFE0","sub_82C0F6C0"]
BLS = ["sub_82CC6478","sub_82470CB0","sub_823E8440","sub_8247BDC8","sub_82C59350",
       "sub_82C02AF8","sub_82CF6920","sub_82A7E6B0","sub_82A7DE0C","sub_82CBC650",
       "sub_82CBE598","sub_82CBB0D0","sub_830ECF20","sub_82A7DE00","sub_82A7DE04",
       "sub_82A7DDFC","sub_82A7FE00","sub_823FD208","sub_82A90538","sub_82CBC470",
       "sub_831ECE6C","sub_82CC5F48","sub_831ECE7C","sub_82A7DE04","sub_82CBCB0D0",
       "sub_82CBE598","sub_82CBCE50"]
names=set(); addr={}
SET=re.compile(r"SetFunction\(\s*(0x[0-9A-Fa-f]+)\s*,\s*([A-Za-z_][A-Za-z0-9_]*)\s*\)")
n=0
with io.open(REG, encoding="utf-8", errors="replace") as f:
    for ln in f:
        m=SET.search(ln)
        if m:
            names.add(m.group(2)); addr.setdefault(m.group(2),[]).append(int(m.group(1),16)); n+=1
print("in-file control: %d SetFunction lines, %d distinct names" % (n, len(names)))
print()
bad=[]
for grp,lst in (("CYCLE",CYCLE),("BL-TARGETS",BLS)):
    miss=[x for x in lst if x not in names]
    print("%s: %d/%d present" % (grp, len(lst)-len(miss), len(lst)))
    for m_ in miss: print("   MISSING: %s" % m_); bad.append(m_)
    if grp=="CYCLE":
        for x in lst:
            if x in names: print("   %-16s entries=%d" % (x, len(addr[x])))
print()
print("names that do NOT exist (must not go into kFnWatch): %s" % (bad if bad else "none"))
