import re
from pathlib import Path
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
DEF = re.compile(r"^DEFINE_REX_FUNC\((\w+)")
want = {"sub_82410630","sub_8240A9D8","sub_8240A7E8","sub_8240A2F0","sub_824090B0",
        "sub_82A74820","sub_82A746F8","sub_82441690","sub_82A8B9B8"}
out = {}
for p in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
    cur=None; buf=[]
    def flush(n,b):
        if n in want:
            calls = re.findall(r"__imp__(\w+)\(", "\n".join(b))
            out[n]=(p.name, calls)
    for line in p.read_text(errors="replace").splitlines():
        m=DEF.match(line)
        if m:
            flush(cur,buf); cur=m.group(1); buf=[]
        elif cur is not None:
            buf.append(line)
    flush(cur,buf)
print("resolved %d/%d target functions" % (len(out), len(want)))
for n in sorted(out):
    f,calls = out[n]
    print("\n%s  (%s)" % (n,f))
    if not calls: print("   <no import calls>")
    for c in sorted(set(calls)): print("   __imp__%s" % c)
