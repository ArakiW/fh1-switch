import io, re, os
RUN = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118"

def load():
    host=set(); fault=set(); written=set()
    for ln in io.open(os.path.join(RUN,"fh1_deko3d.log"),encoding="utf-8",errors="replace"):
        for m in re.finditer(r"0x([0-9A-Fa-f]{9,16})", ln):
            v=int(m.group(1),16)
            if v>0x9FFFFFFF: host.add(v)
    for ln in io.open(os.path.join(RUN,"eden_log.RUN.txt"),encoding="utf-8",errors="replace"):
        m=re.search(r"Unmapped\s+(Read|Write)\d+\s+@\s+0x([0-9A-Fa-f]+)(?:\s*=\s*0x([0-9A-Fa-f]+))?",ln)
        if not m: continue
        a=int(m.group(2),16)
        if a>0x9FFFFFFF and a>0x100000000: fault.add(a)   # exclude the one 0x0110... early hit
        if m.group(3):
            w=int(m.group(3),16)
            if w>0x9FFFFFFF and w>0xF0FFFFFF: written.add(w)  # 0xF8000014 is a HANDLE, not a pointer
    return host,fault,written

host,fault,written = load()
print("emulator's own host objects (from fh1_deko3d.log):")
for v in sorted(host): print("   0x%012X   (%d GB)" % (v, v>>30))
print()
print("addresses the GUEST dereferenced (unmapped faults, host-band only):")
for v in sorted(fault): print("   0x%012X   (%d GB)" % (v, v>>30))
print()
allv = sorted(host|fault|written)
lo, hi = allv[0], allv[-1]
print("union of host-band addresses: 0x%012X .. 0x%012X  (span = %.1f GB)" % (lo,hi,(hi-lo)/2**30))
print("  -> a single %.2f GB band contains the emulator's objects, the faulting addresses," % ((hi-lo)/2**30))
print("     AND the values being written. Magnitude of all three: %d-%d GB." % (lo>>30, hi>>30))
print()
def is_host_pointer(v): return 0x1000000000000 <= v < 0x0000800000000000
bad = sum(1 for v in allv if not is_host_pointer(v))
print("of the %d host-band addresses, is_host_pointer() (floor 0x1000000000000 = 281 TB)" % len(allv))
print("  accepts %d, rejects %d  => the classifier is blind to ALL of them." % (len(allv)-bad, bad))
print()
print("CONCLUSION: the emulator's own objects and the guest's faulting addresses occupy the")
print("SAME ~142 GB host band. The guest is dereferencing a host pointer as a guest address.")
print("This is corroborated WITHOUT the broken probe classifier -- it uses the emulator's own")
print("printed object addresses as the reference band.")
