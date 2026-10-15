import re, collections

base = r"E:/AI/FH1_SWITCH/eden-test/runs/fnwatch-20261007-150118/"
hl = open(base + "fh1_handle_census.log", errors="replace").read().splitlines()
hb = [l for l in hl if l.startswith("HANDLE-CENSUS-HB")]
rows = []
for l in hb:
    p = int(re.search(r"pass=(\d+)", l).group(1))
    live = int(re.search(r"live=(\d+)", l).group(1))
    alloc = int(re.search(r"alloc=(\d+)", l).group(1))
    rows.append((p, live, alloc))
print("pass live alloc")
for r in rows[:8]:
    print("  %3d %5d %5d" % r)
print("  ...")
for r in rows[-5:]:
    print("  %3d %5d %5d" % r)

# fault cycles per heartbeat: use the guest_gap log which stamps pass numbers
# and the eden fault stream timestamps, both in wall-clock seconds.
gg = open(base + "fh1_guest_gap.log", errors="replace").read().splitlines()
print("\nguest_gap PASS headers (sample):")
for l in [x for x in gg if x.startswith("===== PASS")][:3]:
    print("  ", l[:110])

f = base + "eden_log.RUN.txt"
pat = re.compile(r"\[ *([0-9.]+)\] HW\.Memory <Error> core/memory\.cpp:(\d+):operator\(\): Unmapped (\w+?)(\d+) @ 0x([0-9A-Fa-f]+)")
marks = []
for ln in open(f, errors="replace"):
    m = pat.search(ln)
    if m and int(m.group(5),16) == 0x21E0B3BFF0 and m.group(3)+m.group(4) == "Write64":
        marks.append(float(m.group(1)))
print("\nfault-cycle count:", len(marks))
print("first cycle t=%.3f  last t=%.3f" % (marks[0], marks[-1]))

print("\n=== live objects at fault onset (pass nearest t=21) ===")
print("census reached live=%d by pass %d" % (rows[-1][1], rows[-1][0]))
print("census live trajectory:", [(r[0], r[1]) for r in rows[::10]])
print("\nfault cycles per heartbeat = 665 / 70 = %.2f" % (665/70))
print("census live objects at end  = %d" % rows[-1][1])