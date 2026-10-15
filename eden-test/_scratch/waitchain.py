import os, re

GEN = r"E:/AI/FH1_SWITCH/.local/pinyon-shift/.local/generated"
OUT = r"E:/AI/FH1_SWITCH/eden-test/_scratch/blockchain"
os.makedirs(OUT, exist_ok=True)

TARGETS = ["sub_82C07068", "sub_82C010A0", "sub_82A7D410", "sub_82A7C890"]
DEFPAT = {t: re.compile(r'DEFINE_REX_FUNC\(%s\)' % re.escape(t)) for t in TARGETS}
INTEREST = re.compile(r'Rtl(Enter|Leave|TryEnter)CriticalSection|82465eb8|82465ec0|NtWait|'
                      r'WaitForSingleObject|KeWait|__imp__Rtl', re.I)

for t in TARGETS:
    pat = DEFPAT[t]
    hit = False
    for mod in ("default", "xmedia", "speech"):
        d = os.path.join(GEN, mod)
        for fn in sorted(os.listdir(d), key=lambda s: (len(s), s)):
            if not (fn.startswith("pinyon_shift_recomp.") and fn.endswith(".cpp")):
                continue
            data = open(os.path.join(d, fn), "rb").read().decode("latin-1")
            m = pat.search(data)
            if not m:
                continue
            lines = data.split("\n")
            start = data.count("\n", 0, m.start()) + 1
            depth, began, out = 0, False, []
            for i in range(start - 1, min(len(lines), start + 900)):
                L = lines[i]
                out.append((i + 1, L))
                for ch in L:
                    if ch == "{": depth += 1; began = True
                    elif ch == "}": depth -= 1
                if began and depth <= 0:
                    break
            p = os.path.join(OUT, "%s__wait.txt" % t)
            with open(p, "w", encoding="utf-8", newline="\n") as fh:
                fh.write("%s @ %s line %d, %d lines\n" % (t, mod, start, len(out)))
                for n, L in out:
                    fh.write("%d\t%s\n" % (n, L))
            print("=== %s : %s line %d, %d lines" % (t, mod, start, len(out)))
            # print only the calls, in order, with their line numbers
            for n, L in out:
                if INTEREST.search(L):
                    print("   %6d| %s" % (n, L.strip()[:130]))
            print()
            hit = True
            break
        if hit:
            break
    if not hit:
        print("=== %s : NOT FOUND" % t)