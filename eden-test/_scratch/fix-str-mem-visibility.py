"""Two edits, one cause: fh1_str_mem() was removed from the host TU but the guest TU
still declared and called it, so the link failed with an undefined reference.

The single-TU syntax check cannot catch this -- it compiles the host TU alone and
the guest call site is not in it.  Only the link sees it, which is why the build
script's content gate refused to deploy.  That gate has now fired twice, both times
on a build that reported success upstream of the failure.

Fix: expose g_str_mem itself instead of a wrapper function.  Drop `static` in the
host TU and declare it `extern` in the guest TU.  A variable is the right shape here
anyway: the heartbeat writes it, the hook reads it, and there is nothing to compute.
"""
from pathlib import Path

HOST = Path(r"E:\AI\FH1_SWITCH\projects\nro-slimming\src\fh1_switch_main_extdata.cpp")
GUEST = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default\pinyon_shift_recomp.15.cpp")

h = HOST.read_text(encoding="utf-8")
old = "static rex::memory::Memory* g_str_mem = nullptr;"
new = ("// NOT static: pinyon_shift_recomp.15.cpp reads this from the guest side.  A\n"
       "// wrapper function was tried first and the link failed on it -- a single-TU syntax\n"
       "// check cannot see that class of mistake, only the link can.\n"
       "rex::memory::Memory* g_str_mem = nullptr;")
if old in h:
    h = h.replace(old, new, 1)
    print("host: g_str_mem is now externally visible")
else:
    print("host: g_str_mem declaration not in the expected form -- check before deploying")

HOST.write_bytes(h.encode("utf-8"))

g = GUEST.read_text(encoding="utf-8")
gold = "extern rex::memory::Memory* fh1_str_mem();"
gnew = "extern rex::memory::Memory* g_str_mem;"
if gold in g:
    g = g.replace(gold, gnew, 1)
    g = g.replace("static_cast<std::uint32_t>(ctx.lr), fh1_str_mem());",
                  "static_cast<std::uint32_t>(ctx.lr), g_str_mem);", 1)
    print("guest: now references g_str_mem")
else:
    print("guest: fh1_str_mem declaration not found -- check before deploying")

GUEST.write_bytes(g.encode("utf-8"))

after_h = HOST.read_text(encoding="utf-8")
after_g = GUEST.read_text(encoding="utf-8")
ok = True
if "static rex::memory::Memory* g_str_mem" in after_h:
    print("POST-CHECK FAIL: host still has the static definition"); ok = False
if "fh1_str_mem" in after_h or "fh1_str_mem" in after_g:
    print("POST-CHECK FAIL: fh1_str_mem still referenced somewhere"); ok = False
if "extern rex::memory::Memory* g_str_mem;" not in after_g:
    print("POST-CHECK FAIL: guest does not declare g_str_mem"); ok = False
if "g_str_mem);" not in after_g:
    print("POST-CHECK FAIL: guest does not pass g_str_mem"); ok = False
print("POST-CHECK OK" if ok else "POST-CHECK FAILED")