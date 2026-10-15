# -*- coding: utf-8 -*-
import os,re
BASE=r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"
TUS=sorted(f for f in os.listdir(BASE) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp"))
pats={"NtCreateEvent":re.compile(r"NtCreateEvent"),
      "NtCreateSemaphore":re.compile(r"NtCreateSemaphore"),
      "ExCreateThread":re.compile(r"ExCreateThread"),
      "RtlCreateUserThread":re.compile(r"RtlCreateUserThread"),
      "NtCreateThreadEx":re.compile(r"NtCreateThreadEx"),
      "PsCreateThread":re.compile(r"PsCreateThread"),
      "CreateThread":re.compile(r"CreateThread")}
found={k:[] for k in pats}
for t in TUS:
    with open(os.path.join(BASE,t),encoding="utf-8",errors="replace") as f:
        for i,l in enumerate(f,1):
            for k,rx in pats.items():
                if rx.search(l): found[k].append((t,i,l.strip()))
for k in pats:
    print("### %s : %d"%(k,len(found[k])))
    for e in found[k][:20]: print("    %s:%d: %s"%(e[0],e[1],e[2][:110]))
