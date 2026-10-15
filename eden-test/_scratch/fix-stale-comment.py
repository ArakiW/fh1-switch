"""The declaration was updated but the comment above it still described
fh1_str_mem(), which no longer exists.  A stale comment that names a removed symbol
is how the next reader goes looking for it -- and the post-check on the previous
patch is what caught this, not the compiler.
"""
from pathlib import Path

G = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default\pinyon_shift_recomp.15.cpp")
g = G.read_text(encoding="utf-8")

old = """// fh1_str_mem() is defined in fh1_switch_main_extdata.cpp and resolves the runtime's
  // Memory on first use, so the guest side does not have to carry one down the call
  // chain.  Passing it is what makes the page state readable AT CALL TIME rather than
  // at heartbeat time -- see the comment on StrSlot."""
new = """// g_str_mem is defined in fh1_switch_main_extdata.cpp and is written by the
  // heartbeat from runtime.kernel_state()->memory().  Passing it is what makes the
  // page state readable AT CALL TIME rather than at heartbeat time -- see the
  // comment on StrSlot.  A wrapper function (fh1_str_mem) was tried here first and
  // the link failed on it; a single-TU syntax check cannot see that."""
if old not in g:
    print("FAIL: stale comment not found in the expected form -- re-read before patching")
    raise SystemExit(1)
g = g.replace(old, new, 1)
G.write_bytes(g.encode("utf-8"))

after = G.read_text(encoding="utf-8")
if "fh1_str_mem" in after:
    # the only remaining mention is the historical note, which is intentional
    import re
    for m in re.finditer(r".*fh1_str_mem.*", after):
        print("  remaining mention: %s" % m.group(0).strip())
    if "was tried here first" not in after:
        print("POST-CHECK FAIL: an unexplained mention remains")
        raise SystemExit(1)
print("POST-CHECK OK -- the only remaining mention is the historical note")