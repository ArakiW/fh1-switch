import re, sys
from pathlib import Path
GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
files = sorted(GEN.glob("pinyon_shift_recomp.*.cpp"))
print("TU files scanned:", len(files))
DEF = re.compile(r"^DEFINE_REX_FUNC\((\w+)")
targets = ["__imp__KeSetEvent(", "__imp__KeWaitForSingleObject(",
           "__imp__NtWaitForSingleObjectEx(", "__imp__KeWaitForMultipleObjects(",
           "__imp__NtReleaseSemaphore(", "__imp__NtSetEvent(",
           "__imp__RtlEnterCriticalSection("]
hits = {t: {} for t in targets}
tus = set()
funcs = 0
for p in files:
    tus.add(p.name)
    name = None
    for line in p.read_text(errors="replace").splitlines():
        m = DEF.match(line)
        if m:
            name = m.group(1); funcs += 1; continue
        if name is None: continue
        for t in targets:
            if t in line:
                hits[t].setdefault(name, [p.name, 0])
                hits[t][name][1] += 1
print("guest functions scanned (DEFINE_REX_FUNC):", funcs)
print("distinct TU basenames:", len(tus))
print()
for t in targets:
    d = hits[t]
    tot = sum(v[1] for v in d.values())
    print("%-36s callsites=%-5d in %d functions" % (t, tot, len(d)))
print()
print("=== KeSetEvent call sites, by function ===")
for n, (f, c) in sorted(hits["__imp__KeSetEvent("].items(), key=lambda kv: kv[0]):
    print("  %-18s x%-3d %s" % (n, c, f))
print()
print("=== wait call sites, by function ===")
for t in ("__imp__KeWaitForSingleObject(", "__imp__NtWaitForSingleObjectEx(", "__imp__KeWaitForMultipleObjects("):
    for n, (f, c) in sorted(hits[t].items(), key=lambda kv: kv[0]):
        print("  %-36s %-18s x%d %s" % (t, n, c, f))
