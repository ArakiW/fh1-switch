import os, re

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TARGETS = ["sub_82A81080", "sub_82A810A0", "sub_82A83318", "sub_82CFC648", "sub_82A7E930"]

# Show the FIRST occurrence line of each target verbatim, wherever it is,
# plus classify by what precedes it on the line.
pat = re.compile(r'(sub_82[0-9A-Fa-f]{6})')
for t in TARGETS:
    print("\n########## %s ##########" % t)
    shown = 0
    for fn in sorted(os.listdir(ROOT)):
        if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
            continue
        path = os.path.join(ROOT, fn)
        with open(path, "rb") as fh:
            data = fh.read()
        low = data.lower()
        tb = t.lower().encode()
        idx = low.find(tb)
        if idx < 0:
            continue
        line_no = data.count(b"\n", 0, idx) + 1
        bol = data.rfind(b"\n", 0, idx) + 1
        eol = data.find(b"\n", idx)
        line = data[bol:eol].decode("latin-1")
        print("  %s:%d" % (fn, line_no))
        print("     %s" % line.rstrip()[:150])
        shown += 1
        if shown >= 3:
            break
    if shown == 0:
        print("  (not found in any recomp .cpp)")