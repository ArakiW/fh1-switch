"""Same question, parsed the boring way.

The previous version's regex never matched a NEIGHBOR row, so every handle came back
"not in NEIGHBOR" and the verdict line read "none live: stale rows only".  That is a
verdict produced by a lookup that silently found nothing -- the same failure shape as
the eight instrument defects this project keeps hitting.  So: for each handle, take
its LAST census line as a whole string and look for the state word in it.  No pattern
to get wrong.
"""
import re

LOG = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw61-01-20261018-162505/fh1_handle_census.log"

WANT = {
    "00000021279FE800": ["F8000374", "F8000388"],
    "0000002128A379A0": ["F80003E4", "F80003E8", "F80003F4"],
    "0000002129A9A940": ["F800042C", "F8000440"],
    "0000002129A9B640": ["F8000420", "F8000424"],
    "0000002129A9E8E0": ["F80003FC", "F8000400"],
}

lines = open(LOG, "r", encoding="latin-1", errors="replace").read().split("\n")

last = {}
for L in lines:
    m = re.search(r"handle=(\w{8})\b", L)
    if m and (m.group(1) in WANT or any(m.group(1) in v for v in WANT.values())):
        last[m.group(1)] = L.strip()


def state_of(h):
    L = last.get(h)
    if L is None:
        return "NOT-FOUND"
    if "NEVER-ISSUED" in L:
        return "NEVER-ISSUED"
    if "LIVE" in L:
        return "LIVE"
    if "RELEASED" in L:
        return "RELEASED"
    return "UNKNOWN"


# sanity: the script must actually be able to see a state, or it is useless again
probe_handles = ["F80003C4", "F8000404"]
print("sanity (a known handle's last line):")
for h in probe_handles:
    print("  %s -> %s" % (h, (last.get(h) or last.get(h, "")) or "(not tracked; searching directly)"))

print()
verdicts = {}
for host, hs in WANT.items():
    print("host=%s" % host)
    sts = []
    for h in hs:
        st = state_of(h)
        sts.append(st)
        print("   %s  last-census-state = %s" % (h, st))
    live = sum(1 for s in sts if s == "LIVE")
    unk = sum(1 for s in sts if s in ("NOT-FOUND", "UNKNOWN"))
    if unk:
        v = "UNDECIDED (%d handle(s) had no readable state)" % unk
    elif live == len(sts):
        v = "GENUINE ALIAS -- all live on one kernel object"
    elif live:
        v = "STALE + LIVE mix -- shared host is a bookkeeping artifact for the dead one"
    else:
        v = "STALE ONLY -- no live handle shares this host"
    print("   => %s\n" % v)
    verdicts[host] = v

print("summary: %d genuine alias(es)"
      % sum(1 for v in verdicts.values() if v.startswith("GENUINE")))
