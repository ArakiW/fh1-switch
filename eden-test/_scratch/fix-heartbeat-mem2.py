"""Insert the g_str_mem hand-off into the heartbeat, line-ending safe.

Two mistakes avoided here, both made earlier in this session:
  - read_text() in default mode converts CRLF to LF, and writing it back with
    newline="" would silently rewrite the WHOLE file's line endings;
  - an exact-string anchor kept missing because the file's endings are not what
    the anchor assumed.  So: read with newline="" (bytes preserved), match with a
    regex that tolerates \r?\n, and write back with newline="" (no translation).
The file's line-ending count is checked before and after so a silent rewrite of
the whole file is caught rather than assumed away.
"""
import re
from pathlib import Path

F = Path(r"E:\AI\FH1_SWITCH\projects\nro-slimming\src\fh1_switch_main_extdata.cpp")
raw = F.read_bytes()
crlf_before = raw.count(b"\r\n")
lf_before = raw.count(b"\n")
txt = raw.decode("utf-8")          # newline-free: bytes keep their \r\n

print("line endings before: CRLF=%d  total-LF=%d" % (crlf_before, lf_before))

if "g_str_mem = ks->memory();" in txt:
    print("already patched")
else:
    pat = re.compile(
        r"(if \(auto\* ks = runtime\.kernel_state\(\)\) \{\r?\n)(\s*)(fh1_waiter_search_job_queue_tick)")
    m = pat.search(txt)
    if not m:
        print("FAIL: heartbeat anchor not found -- re-read it before patching")
        raise SystemExit(1)
    indent = m.group(2)
    nl = "\r\n" if "\r\n" in m.group(1) else "\n"
    ins = (m.group(1)
           + indent + "// Hand the guest-side hook the Memory object so it can query page" + nl
           + indent + "// state at CALL time rather than at heartbeat time -- the two can" + nl
           + indent + "// differ, and the difference is the whole measurement.  Until this" + nl
           + indent + "// first runs the hook reports 0xEE (undetermined) rather than" + nl
           + indent + "// guessing a commit state." + nl
           + indent + "g_str_mem = ks->memory();" + nl
           + indent + "fh1_waiter_search_job_queue_tick")
    txt = txt[:m.start()] + ins + txt[m.end():]
    print("inserted g_str_mem hand-off")

old = "The strings the guest is hashing, handed over from the recompiled guest"
new = ("The pointer the guest hands to its string parser (sub_82CFC530). The word\n"
       "          // 'hashing' in an earlier version of this comment was wrong and is\n"
       "          // retracted: that function is a parser whose return value selects a\n"
       "          // record, and whether its argument is text was never established.")
if old in txt:
    txt = txt.replace(old, new, 1)
    print("retired the 'hashing' wording")
else:
    print("note: 'hashing' wording not present")

F.write_bytes(txt.encode("utf-8"))

raw2 = F.read_bytes()
crlf_after = raw2.count(b"\r\n")
lf_after = raw2.count(b"\n")
print("line endings after : CRLF=%d  total-LF=%d" % (crlf_after, lf_after))
if crlf_after != crlf_before:
    print("POST-CHECK WARNING: CRLF count changed %d -> %d" % (crlf_before, crlf_after))

after = raw2.decode("utf-8")
assert "g_str_mem = ks->memory();" in after, "hand-off missing"
assert "The strings the guest is hashing" not in after, "retracted wording still present"
print("POST-CHECK OK")