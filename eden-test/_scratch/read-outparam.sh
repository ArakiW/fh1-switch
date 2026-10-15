#!/bin/bash
# Pair every "AR grant" (what the host told the guest) against the guest's own
# NtAlloc readback and against the highest address the guest then touched.
set -u
S=/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc
T=$S/fh1_trace.log
echo "=== AR grant lines (the new out-parameter readback) ==="
grep -c 'AR grant base=' "$T" | sed 's/^/  count: /'
grep 'AR grant base=' "$T" | head -6 | sed 's/^/  /'
echo "  ..."
grep 'AR grant base=' "$T" | tail -4 | sed 's/^/  /'
echo ""
echo "=== reconcile: highest granted end vs the first faulting address ==="
python3 - <<'PY'
import re, io
T='/work/tools/Eden-Windows-v0.2.1-pgo/user/sdmc/fh1_trace.log'
grants=[]; allocs=[]
for ln in io.open(T, errors='replace'):
    m=re.search(r'AR grant base=([0-9A-Fa-f]+) size=([0-9A-Fa-f]+) pages=(\d+) asked_size=([0-9A-Fa-f]+)', ln)
    if m: grants.append((int(m.group(1),16), int(m.group(2),16), int(m.group(3)), int(m.group(4),16)))
    m=re.search(r'NtAlloc -> base=([0-9A-Fa-f]+) size=([0-9A-Fa-f]+)', ln)
    if m: allocs.append((int(m.group(1),16), int(m.group(2),16)))
print(f"  grants seen          : {len(grants)}")
print(f"  NtAlloc readbacks    : {len(allocs)}")
if grants:
    hi = max(b+s for b,s,_,_ in grants)
    lo = min(b for b,_,_,_ in grants)
    top = max(b for b,_,_,_ in grants)
    print(f"  granted range        : {lo:#010x} .. {hi:#010x}  ({hi-lo} B, {(hi-lo)//1024} pages)")
    print(f"  highest page granted : {top:#010x}  covers through {top+0xFFF:#010x}")
    # does every grant have size == pages*0x1000 and asked_size sane?
    bad=[g for g in grants if g[1] != g[2]*0x1000]
    print(f"  grants where size != pages*0x1000 : {len(bad)}  {[(hex(b),hex(s),p) for b,s,p,_ in bad[:5]]}")
    bad2=[g for g in grants if g[3] not in (0x1000,0x4000)]
    print(f"  grants with an unexpected asked_size: {len(bad2)}  {[(hex(b),hex(a)) for b,_,_,a in bad2[:5]]}")
    # POSITIVE CONTROL: at least one grant must be well formed
    assert any(g[1]==g[2]*0x1000 for g in grants), "POSITIVE CONTROL FAILED: no well-formed grant"
    print("  POSITIVE CONTROL ok: at least one grant is internally consistent")
PY
echo ""
echo "=== where the guest first faulted in view0 this run ==="
D=$(ls -1d /work/eden-test/runs/outparam-* 2>/dev/null | tail -1)
grep -oE 'Unmapped Read32 @ 0x00000001300[0-9A-F]+' "$D"/eden_log.RUN.txt 2>/dev/null \
  | grep -oE '0x300[0-9A-F]+' | sort -u | head -3 | sed 's/^/  /'
echo "  (lowest three guest-virtual addresses Eden reported unmapped)"
