import re, sys, os, glob

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"
pats = sorted(glob.glob(os.path.join(RUNS, "fnw64-*", "fh1_crash.log")))
if not pats:
    sys.exit("no fnw64 crash logs")

for p in pats:
    data = open(p, "rb").read()
    tag = os.path.basename(os.path.dirname(p))
    rows = [L for L in data.split(b"\n") if b"F-handle=" in L]
    print("=" * 88)
    print("%s   rows=%d   bytes=%d" % (tag, len(rows), len(data)))
    # sanity: does ANY row carry a non-empty start= value?
    withstart = [L for L in rows if re.search(rb"start=[0-9A-F]{8}", L)]
    print("  rows with an 8-hex-digit start=: %d" % len(withstart))
    print("  rows with caller_lr=<8 hex>   : %d"
          % len([L for L in rows if re.search(rb"caller_lr=[0-9A-F]{8}", L)]))
    print("  rows with caller_lr=UNMAPPED : %d"
          % len([L for L in rows if b"caller_lr=UNMAPPED" in L]))
    print("  --- last 4 rows, RAW BYTES (repr, so nothing is rendered away) ---")
    for L in rows[-4:]:
        print("   ", repr(L))

# Also: the same field on an older build, to prove the column ever worked.
old = os.path.join(RUNS, "fnw63-03-20261019-011121", "fh1_crash.log")
if os.path.exists(old):
    d = open(old, "rb").read()
    rows = [L for L in d.split(b"\n") if b"F-handle=" in L]
    print("=" * 88)
    print("CONTROL: fnw63-03 (previous build, no caller_lr column)")
    print("  rows with an 8-hex-digit start=: %d of %d"
          % (len([L for L in rows if re.search(rb"start=[0-9A-F]{8}", L)]), len(rows)))
    for L in rows[-2:]:
        print("   ", repr(L))
