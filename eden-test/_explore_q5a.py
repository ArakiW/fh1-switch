import re, collections
A=r"E:\AI\FH1_SWITCH\eden-test\runs\imptotals-20261003-163226\eden_log.RUN.txt"
B=r"E:\AI\FH1_SWITCH\eden-test\runs\hostptr-20261003-174548\eden_log.RUN.txt"
def load(p): return open(p,"r",encoding="utf-8",errors="replace").read().splitlines()
LA,LB=load(A),load(B)
print("== Q5: eden banner / device lines, both runs ==")
for tag,L in (("A",LA),("B",LB)):
    print(" -- %s (first 40 lines, non-FS-noise) --"%tag)
    for ln in L[:40]:
        if "Service.FS" in ln and "GetFileTimeStampRaw" in ln: continue
        print("    "+ln[:190])
    print()
