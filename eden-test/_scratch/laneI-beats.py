import re, collections

base = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/"

# 1. heartbeat count from crash log
cl = open(base + "fh1_crash.log", errors="replace").read().splitlines()
hb = [l for l in cl if l.startswith("THREADS (")]
print("THREADS( lines in crash log:", len(hb))
stacks = [l for l in cl if l.startswith("  STACK ")]
print("STACK lines:", len(stacks))
vt = [l for l in cl if l.startswith("WORKER-VTABLE")]
print("in crash log WORKER-VTABLE:", len(vt))

# 2. census hb
hl = open(base + "fh1_handle_census.log", errors="replace").read().splitlines()
hb2 = [l for l in hl if l.startswith("HANDLE-CENSUS-HB")]
print("HANDLE-CENSUS-HB lines:", len(hb2))
print("  last:", hb2[-1][:160] if hb2 else None)

# 3. hostptr scan passes
hp = open(base + "fh1_hostptr_scan.log", errors="replace").read().splitlines()
ps = [l for l in hp if l.startswith("HOSTPTR-SCAN seq=")]
print("HOSTPTR-SCAN passes:", len(ps))
print("  last:", ps[-1][:200] if ps else None)

# 4. guest gap passes
gg = open(base + "fh1_guest_gap.log", errors="replace").read().splitlines()
gp = [l for l in gg if l.startswith("===== PASS")]
print("guest_gap PASS headers:", len(gp))
print("  last:", gp[-1][:120] if gp else None)

# 5. waiter job queue passes
wq = open(base + "fh1_waiter_search.log", errors="replace").read().splitlines()
jq = [l for l in wq if l.startswith("JOB-QUEUE pass=")]
print("JOB-QUEUE passes:", len(jq))
print("  last:", jq[-1][:120] if jq else None)

# 6. trace alive marks
tr = open(base + "fh1_trace.log", errors="replace").read().splitlines()
al = [l for l in tr if "alive" in l]
print("trace alive lines:", len(al), al[-1][:80] if al else None)