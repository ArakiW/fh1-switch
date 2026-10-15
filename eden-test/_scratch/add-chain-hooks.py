"""Add one entry-level call-site counter to each of two guest functions.

The anchor has to include the DEFINE_REX_FUNC line, because `ctx.dispatch_address = 0;`
appears in all 76,265 functions and anchoring on it would patch all of them.

  level 0 -> sub_82C06AD8  (recomp.180.cpp)  names the caller of sub_82CFC530
  level 1 -> sub_824E2E48  (recomp.218.cpp)  names the caller of sub_82C06AD8

Post-check per file: exactly one insertion, and the DEFINE count unchanged.
"""
import re
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")
JOBS = [
    ("pinyon_shift_recomp.180.cpp", "sub_82C06AD8", 0, "sub_82C06AD8 is hop 2"),
    ("pinyon_shift_recomp.218.cpp", "sub_824E2E48", 1, "sub_824E2E48 is hop 3"),
]
DECL = ("#if FH1_CALL_CENSUS\n"
        "extern void fh1_call_probe(std::uint32_t level, std::uint32_t site);\n"
        "#endif\n")

for fname, fn, level, why in JOBS:
    p = GEN / fname
    t = p.read_text(encoding="utf-8")
    if "fh1_call_probe" in t:
        print("%s: already patched" % fname)
        continue
    n_defs_before = t.count("DEFINE_REX_FUNC(")
    # anchor: the DEFINE line plus the three statements that follow it verbatim
    pat = re.compile(
        r"(DEFINE_REX_FUNC\(" + re.escape(fn) + r"\) \{\n"
        r"\tREX_FUNC_PROLOGUE\(\);\n"
        r"\tuint32_t ea\{\};\n"
        r"\tconst uint32_t rex_dispatch_address = ctx\.dispatch_address;\n"
        r"\tctx\.dispatch_address = 0;\n)", re.M)
    m = pat.search(t)
    if not m:
        print("%s: ANCHOR NOT FOUND -- inspect %s by hand before patching" % (fname, fn))
        raise SystemExit(1)
    ins = m.group(1) + (
        "#if FH1_CALL_CENSUS\n"
        "\t// ctx.lr is the caller's return address, so this names the CALL SITE exactly.\n"
        "\t// %s: the static call-site enumeration cannot reach this path, so it is\n"
        "\t// counted here rather than searched for.  Level %d.\n"
        "\tfh1_call_probe(%du, static_cast<std::uint32_t>(ctx.lr));\n"
        "#endif\n" % (why, level, level))
    t2 = t[:m.start()] + ins + t[m.end():]
    # put the forward declaration just before the function
    t2 = t2[:m.start()] + DECL + t2[m.start():]
    p.write_text(t2, encoding="utf-8")
    n_defs_after = p.read_text(encoding="utf-8").count("DEFINE_REX_FUNC(")
    print("%s: patched %s (level %d), DEFINE count %d -> %d, hook present=%s"
          % (fname, fn, level, n_defs_before, n_defs_after, "fh1_call_probe" in t2))
    if n_defs_before != n_defs_after:
        print("  POST-CHECK FAIL: the DEFINE count changed")
        raise SystemExit(1)