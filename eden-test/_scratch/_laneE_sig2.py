import re
p=r"E:/AI/FH1_SWITCH/eden-test/_scratch/_laneE_signal_sites.txt"
lines=open(p,encoding="utf-8").read().split("\n")
def show(pat,label):
    rx=re.compile(pat)
    sel=[l for l in lines if rx.search(l)]
    print("\n=== %s : %d ==="%(label,len(sel)))
    for s in sel: print("  "+s.strip()[:160])
show(r"\bNtSetEvent\b","NtSetEvent (exact)")
show(r"\bNtReleaseSemaphore\b","NtReleaseSemaphore (exact)")
show(r"SetEvent","any SetEvent")
show(r"setEvent","any setEvent (ci)")
