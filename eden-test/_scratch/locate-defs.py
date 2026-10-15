import os, re, json

ROOT = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated/default"

TARGETS = [
    "sub_82A81080",
    "sub_82A810A0",
    "sub_82A83318",
    "sub_82CFC648",
    "sub_82A7E930",
]

# A definition looks like:  <rettype> sub_XXXX(...   at start of line, i.e. not a call.
DEF_RE = re.compile(rb'^\s*(?:static\s+)?(?:inline\s+)?(?:[A-Za-z_][A-Za-z0-9_]*\s+[\*\s]*)(sub_82[0-9A-Fa-f]{6})\s*\(', re.M)
# call site looks like: sub_82XXXXXXXX(
CALL_RE = re.compile(rb'(sub_82[0-9A-Fa-f]{6})\s*\(')

want = set(t.lower() for t in TARGETS)

results = {t.lower(): {"def": [], "calls": []} for t in TARGETS}

files = [f for f in os.listdir(ROOT) if f.startswith("pinyon_shift_recomp.") and f.endswith(".cpp")]
files.sort(key=lambda s: (len(s), s))

nfiles = 0
for fn in files:
    path = os.path.join(ROOT, fn)
    try:
        with open(path, "rb") as fh:
            data = fh.read()
    except Exception as e:
        print("READFAIL", fn, e)
        continue
    nfiles += 1
    if not any(t.encode() in data.lower() for t in want):
        continue
    low = data.lower()
    for m in CALL_RE.finditer(low):
        name = m.group(1).decode()
        if name in want:
            # figure out line number
            line = data.count(b"\n", 0, m.start()) + 1
            # definition heuristic: a type token precedes the name on the same line
            bol = data.rfind(b"\n", 0, m.start()) + 1
            prefix = data[bol:m.start()]
            is_def = bool(re.match(rb'^\s*[A-Za-z_][A-Za-z0-9_]*[\s\*]+$', prefix))
            rec = {"file": fn, "line": line, "prefix": prefix.decode("latin-1")[-60:]}
            if is_def:
                results[name]["def"].append(rec)
            else:
                results[name]["calls"].append(rec)

print("scanned files:", nfiles)
out = {}
for t in TARGETS:
    k = t.lower()
    d = results[k]["def"]
    c = results[k]["calls"]
    out[t] = {"ndef": len(d), "ncalls": len(c), "defs": d[:5], "calls_sample": c[:5]}
    print("\n=== %s : defs=%d callsites=%d" % (t, len(d), len(c)))
    for r in d[:5]:
        print("   DEF  %s:%d   prefix=%r" % (r["file"], r["line"], r["prefix"]))
    for r in c[:3]:
        print("   call %s:%d   prefix=%r" % (r["file"], r["line"], r["prefix"]))

with open(os.path.join(ROOT, "_locate_defs.json"), "w", encoding="utf-8") as fh:
    json.dump(out, fh, indent=1)
print("\nwrote _locate_defs.json")