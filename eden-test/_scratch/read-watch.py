import os, re, collections

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/spin47-20261007-201948"

def load_lines(fn):
    with open(os.path.join(RUN, fn), "r", encoding="utf-8", errors="replace") as fh:
        return fh.read().split("\n")

print("################ FN-WATCH (fh1_trace.log) ################")
tr = load_lines("fh1_trace.log")
inblock = False
rows = []
for i, L in enumerate(tr):
    if "FN-WATCH" in L:
        inblock = True
        print("%5d| %s" % (i+1, L[:200]))
        continue
    if inblock:
        if L.strip() == "":
            inblock = False
            continue
        rows.append(L)
        print("    | %s" % L[:200])
print("fn-watch rows:", len(rows))

print()
print("################ PC-RING / CRASH (fh1_crash.log) head ################")
cr = load_lines("fh1_crash.log")
print("total lines:", len(cr))
for i, L in enumerate(cr[:80]):
    print("%5d| %s" % (i+1, L[:180]))