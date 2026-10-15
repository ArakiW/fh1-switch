"""Add the hop-4 call-site counter to sub_82CFC5E0 (recomp.8.cpp).

The chain measured so far, with every number from a dedicated counter:
    sub_82CFC530  <- 0x82C06AF8  (inside sub_82C06AD8)
    sub_82C06AD8  <- 0x82CFC614 calls=75  (inside sub_82CFC5E0)
                    0x82CFCC64 calls=114 (inside sub_82CFCC28)
The object pointer is passed straight through every hop (`mr r4,r3`), and its page is
uncommitted at call time.  sub_82CFC5E0 has hundreds of static call sites, so the
caller has to be counted, not searched -- same as every previous hop.

Anchor includes the DEFINE line: `ctx.dispatch_address = 0;` appears in all 76,265
functions and anchoring on it would patch all of them.
"""
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
JOBS = [("pinyon_shift_recomp.8.cpp", "sub_82CFC5E0", 2,
         "sub_82CFC5E0 is hop 4: 75 calls come through its site 0x82CFC614")]
DECL = ("#if FH1_CALL_CENSUS\n"
        "extern void fh1_call_probe(std::uint32_t level, std::uint32_t site);\n"
        "#endif\n")

for fname, fn, level, why in JOBS:
    p = GEN / fname
    t = p.read_text(encoding="utf-8")
    if "fh1_call_probe" in t:
        print("%s: already patched" % fname)
        continue
    n_defs = t.count("DEFINE_REX_FUNC(")
    pat = re.compile(
        r"(DEFINE_REX_FUNC\(" + re.escape(fn) + r"\) \{\n"
        r"\tREX_FUNC_PROLOGUE\(\);\n"
        r"\tuint32_t ea\{\};\n"
        r"\tconst uint32_t rex_dispatch_address = ctx\.dispatch_address;\n"
        r"\tctx\.dispatch_address = 0;\n)", re.M)
    m = pat.search(t)
    if not m:
        print("%s: ANCHOR NOT FOUND for %s -- inspect by hand" % (fname, fn))
        raise SystemExit(1)
    ins = m.group(1) + (
        "#if FH1_CALL_CENSUS\n"
        "\t// %s.  Counted, not searched: this function has hundreds of static call\n"
        "\t// sites and every previous hop had to be resolved this way.\n"
        "\tfh1_call_probe(%du, static_cast<std::uint32_t>(ctx.lr));\n"
        "#endif\n" % (why, level))
    t2 = t[:m.start()] + ins + t[m.end():]
    t2 = t2[:m.start()] + DECL + t2[m.start():]
    p.write_text(t2, encoding="utf-8")
    after = p.read_text(encoding="utf-8")
    print("%s: patched %s (level %d)  DEFINE %d -> %d  hook=%s"
          % (fname, fn, level, n_defs, after.count("DEFINE_REX_FUNC("),
             "fh1_call_probe(%du" % level in after))
    if n_defs != after.count("DEFINE_REX_FUNC("):
        print("  POST-CHECK FAIL: DEFINE count changed")
        raise SystemExit(1)