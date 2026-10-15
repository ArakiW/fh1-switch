"""Insert the g_str_mem hand-off into the heartbeat, and retire the retracted
'hashing' wording.  Done as a script because the block's exact text keeps moving and
an exact-string Edit failed twice; a targeted line-level replace is verifiable."""
from pathlib import Path

F = Path(r"E:\AI\FH1_SWITCH\projects\nro-slimming\src\fh1_switch_main_extdata.cpp")
txt = F.read_text(encoding="utf-8")

# 1. hand the Memory* to the guest-side hook, right where the heartbeat has it
anchor = "        if (auto* ks = runtime.kernel_state()) {\n          fh1_waiter_search_job_queue_tick(ks->memory());\n"
if anchor not in txt:
    print("FAIL: heartbeat anchor not found -- re-read it before patching")
    raise SystemExit(1)
if "g_str_mem = ks->memory();" in txt:
    print("already patched")
else:
    repl = (
        "        if (auto* ks = runtime.kernel_state()) {\n"
        "          // Hand the guest-side hook the Memory object so it can query page\n"
        "          // state at CALL time rather than at heartbeat time -- the two can\n"
        "          // differ, and the difference is the whole measurement.  Until this\n"
        "          // first runs the hook reports 0xEE (undetermined) rather than\n"
        "          // guessing a commit state.\n"
        "          g_str_mem = ks->memory();\n"
        "          fh1_waiter_search_job_queue_tick(ks->memory());\n"
    )
    txt = txt.replace(anchor, repl, 1)
    print("inserted g_str_mem hand-off")

# 2. retire the retracted wording
old_wording = "The strings the guest is hashing, handed over from the recompiled guest"
new_wording = ("The pointer the guest hands to its string parser (sub_82CFC530). The word\n"
               "          // 'hashing' in an earlier version of this comment was wrong and is retracted:\n"
               "          // that function is a parser whose return value selects a record, and\n"
               "          // whether the argument is text was never established.")
if old_wording in txt:
    txt = txt.replace(old_wording, new_wording, 1)
    print("retired the 'hashing' wording")
else:
    print("note: 'hashing' wording not present (already changed?)")

F.write_text(txt, encoding="utf-8", newline="")

# post-checks
after = F.read_text(encoding="utf-8")
assert "g_str_mem = ks->memory();" in after, "hand-off missing"
assert "The strings the guest is hashing" not in after, "retracted wording still present"
print("POST-CHECK OK")
print("occurrences of g_str_mem assignment:", after.count("g_str_mem = ks->memory();"))