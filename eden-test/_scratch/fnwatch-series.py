import re, os, sys

RUNS = r"E:/AI/FH1_SWITCH/eden-test/runs"

KEYS = ("sub_8240AC00", "sub_82A7E6B0", "sub_82CBC650", "sub_82CBB0D0",
        "sub_82CBE598", "sub_8255AE10", "sub_82A72890", "sub_82A746F8",
        "sub_82A74820", "sub_82A7A280", "sub_824843E8", "sub_823ED888",
        "sub_829FD808", "sub_82CC6478", "sub_82A81080")

rowpat = re.compile(r'^\s{2}(sub_[0-9A-Fa-f]+)\s+entries=(\d+)\s?(.*)$')
totpat = re.compile(r'^\s{2}fn_watch_total=(\d+)')

def blocks(path):
    out = []
    cur = None
    for n, L in enumerate(open(path, "r", encoding="latin-1", errors="replace"), 1):
        if L.startswith("FN-WATCH cumulative"):
            cur = {"line": n, "rows": {}, "tot": None}
            out.append(cur)
            continue
        if cur is None:
            continue
        m = rowpat.match(L)
        if m:
            name = m.group(1)
            h = int(m.group(2))
            # live row is the FIRST occurrence in emission order
            if name not in cur["rows"]:
                cur["rows"][name] = h
            continue
        m = totpat.match(L)
        if m:
            cur["tot"] = int(m.group(1))
    return out

tags = sys.argv[1:] or ["fnw56-20261017-174604", "fnw55-20261017-170547"]
for tag in tags:
    p = os.path.join(RUNS, tag, "fh1_call_census.log")
    if not os.path.exists(p):
        print("%s : NO CENSUS LOG" % tag); continue
    bs = blocks(p)
    if not bs:
        print("%s : 0 FN-WATCH blocks" % tag); continue
    print("=" * 100)
    print("%s   blocks=%d   size=%d B" % (tag, len(bs), os.path.getsize(p)))
    last = bs[-1]
    print("  last block at log line %d, fn_watch_total=%s" % (last["line"], last["tot"]))
    print("  %-14s %10s %10s" % ("key", "first_blk", "LAST"))
    fb = bs[0]
    for k in KEYS:
        print("  %-14s %10s %10s" % (k, fb["rows"].get(k, "-"), last["rows"].get(k, "-")))
    # growth curve of fn_watch_total
    print("  fn_watch_total across blocks: %s" % [b["tot"] for b in bs])
    print()
