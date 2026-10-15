import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
reg=os.path.join(BASE,"pinyon_shift_register.cpp")
txt=open(reg,encoding="utf-8",errors="replace").read()
print("register.cpp bytes:",len(txt))
# show the shape of an entry to learn the pattern
m=[l for l in txt.split("\n")[:80]]
print("\n".join(m[:40]))
# find the 9347 area
lines=txt.split("\n")
print("\n--- around line 9347 ---")
for i in range(9335,9360):
    if i-1 < len(lines): print("%6d: %s"%(i,lines[i-1]))
