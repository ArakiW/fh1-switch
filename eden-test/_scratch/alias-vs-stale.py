"""Are the shared host addresses a HANDLE-FACTORY ALIAS, or just stale handles the
census never removed?

Five host addresses are each reported for more than one handle.  Two readings:

  (a) the factory hands out two live handles for one kernel object -> releasing one
      can hit the other's object, which is a second real bug;
  (b) one of the pair was RELEASED and the census kept its row -> the shared host is
      a bookkeeping artifact, not an alias.

The census already records a per-slot state (LIVE / RELEASED / NEVER-ISSUED), so this
is decided by reading those rows rather than by reasoning about it.
"""
import re
import sys

LOG = r"E:/AI/FH1_SWITCH/eden-test/runs/fnw61-01-20261018-162505/fh1_handle_census.log"

alloc = re.compile(r"ALLOC seq=(\d+) handle=(\w+) slot=(\d+)\s+kind=(\w+)\(\d+\)\s+host=(\S+)")
nb = re.compile(r"NEIGHBOR handle=(\w+) slot=(\d+)\s+(\w+)\s+kind=(\w+)\(\d\)\s+host=(\S+)\s+guest=(\S+)\s+alloc_seq=(\d+)")
probe = re.compile(r"PROBE (\w+) slot=(\d+)\s+(\w+)")

text = open(LOG, "r", encoding="latin-1", errors="replace").read()

hostmap = {}
kind = {}
for m in alloc.finditer(text):
    hostmap.setdefault(m.group(5), set()).add(m.group(2))
    kind[m.group(2)] = m.group(4)

# final state per handle: the LAST NEIGHBOR row for it wins
state = {}
guest = {}
for m in nb.finditer(text):
    state[m.group(1)] = m.group(3)
    guest[m.group(1)] = m.group(6)

shared = {h: v for h, v in hostmap.items() if h != "0000000000000000" and len(v) > 1}
print("handles parsed: %d   shared non-zero hosts: %d\n" % (len(kind), len(shared)))

for host, hs in sorted(shared.items()):
    hs = sorted(hs)
    print("host=%s" % host)
    for h in hs:
        print("   %s  kind=%-9s state=%-12s guest=%s"
              % (h, kind.get(h, "?"), state.get(h, "(not in NEIGHBOR)"), guest.get(h, "-")))
    states = {state.get(h, "?") for h in hs}
    if states <= {"LIVE"}:
        print("   => ALL LIVE: this is a genuine alias, two live handles on one object\n")
    elif "LIVE" in states:
        print("   => MIXED: at least one stale handle was not removed; the shared host is"
              " a bookkeeping artifact, NOT proof of aliasing\n")
    else:
        print("   => none live: stale rows only\n")

print("--- census totals ---")
hb = re.findall(r"HANDLE-CENSUS-HB.*", text)
print("  " + (hb[-1] if hb else "(no heartbeat line)"))
