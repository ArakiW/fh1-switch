import os, re

RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/spin47-20261007-201948"
fp = os.path.join(RUN, "fh1_call_census.log")

with open(fp, "r", encoding="utf-8", errors="replace") as fh:
    lines = fh.read().split("\n")

idxs = [i for i, L in enumerate(lines) if "FN-WATCH cumulative" in L]
print("FN-WATCH blocks at lines:", [i+1 for i in idxs])
start = idxs[-1]
print("=== LAST BLOCK (from line %d) ===" % (start+1))
for i in range(start, min(len(lines), start + 120)):
    L = lines[i]
    if i > start and re.match(r"^[A-Z][A-Z0-9 _()\[\].%-]{6,}", L) and "entries=" not in L and "fn_watch_total" not in L:
        print("---- (next section: %s)" % L[:90])
        break
    print(L[:190])

# also: any nonzero rows across all blocks -> show trend for the 3 spin fns
names = ["sub_82A81080", "sub_82A810A0", "sub_82A83318", "sub_82CFC648",
         "sub_8240AC00", "sub_82CC6478", "sub_82A7E6B0", "sub_82470CB0"]
print()
print("=== TREND across all %d blocks ===" % len(idxs))
hdr = "  ".join(n.replace("sub_","") for n in names)
print("blk  " + hdr)
for bi, s in enumerate(idxs):
    vals = {}
    for L in lines[s:s+80]:
        m = re.match(r"\s+(sub_[0-9A-F]{8})\s+entries=(\d+)", L)
        if m and m.group(1) in names:
            vals[m.group(1)] = m.group(2)
        if "fn_watch_total" in L:
            vals["_total"] = re.search(r"fn_watch_total=(\d+)", L).group(1)
            break
    print("%3d  " % bi + "  ".join(vals.get(n, "-").rjust(6) for n in names) + "   tot=" + vals.get("_total", "-"))