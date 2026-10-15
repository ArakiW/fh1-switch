import glob, os, re, sys, collections

D = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
files = sorted(glob.glob(os.path.join(D, "pinyon_shift_recomp.*.cpp")))
hdrs  = sorted(glob.glob(os.path.join(D, "pinyon_shift_funcs.*.h")))
print("POSITIVE CONTROL: cpps=%d hdrs=%d" % (len(files), len(hdrs)))

# control: we know sub_8240A2F0 body exists in 86.cpp
ctl = 0
for f in files:
    t = open(f, encoding="utf-8", errors="replace").read()
    if "lbz r3,268(r13)" in t: ctl += 1
print("CONTROL 'lbz r3,268(r13)' in %d files (expect 1)" % ctl)

def scan(pats, label, group):
    tot = collections.Counter()
    hits = collections.defaultdict(list)
    for f in group:
        try: t = open(f, encoding="utf-8", errors="replace").read()
        except Exception: continue
        for ln, line in enumerate(t.splitlines(), 1):
            for p in pats:
                if re.search(p, line):
                    tot[p] += 1
                    if len(hits[p]) < 12:
                        hits[p].append("%s:%d: %s" % (os.path.basename(f), ln, line.strip()[:150]))
    print("\n===== %s =====" % label)
    for p in pats:
        print("[%s] TOTAL=%d" % (p, tot[p]))
        for h in hits[p]: print("    " + h)
    return tot

W = [r"ctx\.r13\.(u32|u64|s32|s64)\s*=", r"ctx\.r13\.(u32|u64)\s*="]
scan(W, "WRITES to ctx.r13 in guest TUs", files)

R = [r"ctx\.r13"]
scan(R, "ALL ctx.r13 uses in guest TUs", files)

M = [r"\bmrs\b", r"TPIDR", r"thread.pointer", r"__aarch64_read_tp", r"read_tp"]
scan(M, "TLS register / tp reads in guest TUs+headers", files + hdrs)