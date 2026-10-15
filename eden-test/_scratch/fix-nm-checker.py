#!/usr/bin/env python3
"""Repair the guest-instrument presence check in build-verify.sh.

The check was well designed -- it had its own positive control, so a missing nm
reported 0/233 and looked like a clean failure rather than a broken check.  What it
lacked was a working nm: in the ac-switch-builder-llvm18 image
`aarch64-none-elf-nm -C` emits ONE line for these guest objects where `llvm-nm -C`
emits about 2,190.  So every build printed

    CHECKER BROKEN: nm produced nothing; the numbers above are meaningless

and the "did the guest-side hooks actually get compiled into the 233 objects"
dimension was silently unmeasured.  That dimension is the one that distinguishes
"the probe is absent" from "the guest did not call the probe", which is the exact
distinction this project has repeatedly gotten wrong.

The fix does not hardcode llvm-nm: it picks the first tool that actually reads the
control object, and says which one it picked.  A tool that goes missing later then
degrades loudly instead of silently.

Written as a script because the file is CRLF, so an exact-string edit has to fight
the line endings, and because the replacement has to be reviewable as a diff.
"""
import re
import sys
from pathlib import Path

F = Path(r"E:\AI\FH1_SWITCH\eden-test\build-verify.sh")
raw = F.read_bytes()
crlf = raw.count(b"\r\n")
txt = raw.decode("utf-8")
# normalise to LF for matching, and remember so the file can be written back the
# way it was found
nl = "\r\n" if crlf else "\n"
body = txt.replace("\r\n", "\n")

OLD_START = '  for o in "$GUEST_OBJ"/pinyon_shift_recomp.*.o; do'
OLD_END = 'echo "  control sub_* in .o0: $ctl"'
i = body.find(OLD_START)
if i < 0:
    print("FAIL: the loop anchor is not in the file -- re-read it before patching")
    raise SystemExit(1)
j = body.find(OLD_END, i)
if j < 0:
    print("FAIL: the control line is not in the file -- re-read it before patching")
    raise SystemExit(1)
j += len(OLD_END)

NEW = '''  # Tool choice is validated, not hardcoded.  aarch64-none-elf-nm in the
    # ac-switch-builder-llvm18 image emits ONE line for these objects where llvm-nm
    # emits ~2,190, so this whole check degraded to "CHECKER BROKEN" on every build
    # and the presence dimension went unmeasured.  Pick the first tool that actually
    # reads the control object, and name the winner so the control line below is not
    # just a number with no provenance.
  CTL_OBJ="$GUEST_OBJ/pinyon_shift_recomp.0.o"
    NM=""
  for t in llvm-nm aarch64-none-elf-nm nm; do
    if command -v "$t" >/dev/null 2>&1 && [ "$("$t" -C "$CTL_OBJ" 2>/dev/null | wc -l)" -gt 1 ]; then
      NM="$t"
      break
      fi
  done
  if [ -z "$NM" ]; then
    echo "  no usable nm on PATH (tried llvm-nm, aarch64-none-elf-nm, nm)"
    echo "  CHECKER BROKEN: cannot read the guest objects at all"
    withCount=0; withPc=0; tot=0; ctl=0
  else
    echo "  nm in use          : $NM"
    for o in "$GUEST_OBJ"/pinyon_shift_recomp.*.o; do
      tot=$((tot+1))
      if "$NM" -C "$o" 2>/dev/null | grep -q 'fh1_watch::Count'; then
        withCount=$((withCount+1))
        fi
      if "$NM" -C "$o" 2>/dev/null | grep -q 'fh1_pc_sample'; then
        withPc=$((withPc+1))
      fi
    done
    echo "  recomp objects      : $tot"
    echo "  reference Count     : $withCount"
    echo "  reference pc_sample : $withPc"
    # Positive control: a symbol every recomp object defines.  Without it a missing
    # nm would report 0/233 and look like a clean failure rather than a broken check.
    ctl=$("$NM" -C "$CTL_OBJ" 2>/dev/null | grep -c 'sub_')
    echo "  control sub_* in .o0: $ctl"
  fi'''

old_block = body[i:j]
print("=== replacing %d bytes ===" % len(old_block))
print(old_block)
print("=== with ===")
print(NEW)

body = body[:i] + NEW + body[j:]
F.write_bytes(body.replace("\n", nl).encode("utf-8"))
print()
print("written: %s  (%d bytes, line endings %s)"
      % (F, F.stat().st_size, "CRLF" if crlf else "LF"))

# verify the patch took and the file is still valid shell
after = F.read_text(encoding="utf-8")
if "CHECKER BROKEN: cannot read the guest objects at all" not in after:
    print("POST-CHECK FAILED: the new text is not in the file")
    raise SystemExit(1)
if "aarch64-none-elf-nm -C \"$o\"" in after:
    print("POST-CHECK FAILED: the old broken invocation is still present")
    raise SystemExit(1)
print("POST-CHECK OK: patched, and the broken invocation is gone")
