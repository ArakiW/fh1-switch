import re, os, collections
B = r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548"
def rd(p):
    with open(p,"r",encoding="utf-8",errors="replace") as f: return f.read().splitlines()
L=rd(os.path.join(B,"fh1_imports.log"))
h=re.compile(r"^IMPORTS total=(\d+) tail \(([^)]*)\):"); imp=re.compile(r"^\s*IMP\s+(\S+)\s*$")
dumps=[];cur=None
for ln in L:
    m=h.match(ln)
    if m: cur={"idx":len(dumps)+1,"total":int(m.group(1)),"e":[]};dumps.append(cur);continue
    m=imp.match(ln)
    if m and cur is not None: cur["e"].append(m.group(1).replace("__imp__",""))
last=dumps[-1]["e"]
print("== Q1 run B: FINAL 256-entry ring, chronological order ==")
print("FIRST 24 of final ring (oldest surviving):"); [print("  %3d %s"%(i+1,n)) for i,n in enumerate(last[:24])]
print("LAST 32 of final ring (newest = the calls the guest was making when it froze):")
for i,n in enumerate(last[-32:]): print("  %3d %s"%(256-32+i+1,n))
print()
print("== final ring: run-length compression (name x count, in order) ==")
rl=[]; 
for n in last:
    if rl and rl[-1][0]==n: rl[-1][1]+=1
    else: rl.append([n,1])
print(" ".join("%s x%d"%(a,b) for a,b in rl))
print()
print("== Q1 run B: FIRST dump in full ==")
[print("  %s"%n) for n in dumps[0]["e"]]
print()
# does the ring order look oldest->newest? compare overlap of consecutive dumps
ov=sum(1 for a,b in zip(last[:-1],last[1:]) if a==b)
print("adjacent identical names in final ring: %d/255"%ov)
