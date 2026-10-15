#!/usr/bin/env python3
"""Locate the C/C++ source that EMITS 'JOB-QUEUE pass=' (not the scripts that read it).

The previous sweep only turned up shell/ps1/py scripts that CONSUME the log line.
This one drops the extension filter entirely and looks for the literal
"JOB-QUEUE pass=" -- the exact text a printf format string would contain -- across
every file under the workspace, with a size cap and a binary guard.

Positive control: "XT PCR" lives in rexglue/src/system/xthread.cpp and must be
found here too.  If the control misses, the sweep is broken and a 0 is meaningless.
"""
import os
import sys

ROOT = r"E:\AI\FH1_SWITCH"
NEEDLE = "JOB-QUEUE pass="
NEEDLES = [NEEDLE, "JOB-QUEUE", "WORKER-VTABLE", "SPIN-FLAG", "HANDLE-TABLE base="]
CONTROL = "XT PCR guest="
SKIP_DIRS = {".git", "node_modules", "__pycache__", "obj-aarch64", "obj-noprobe"}
MAX_BYTES = 8 * 1024 * 1024


def main():
    control, hits, scanned, skipped_bin, skipped_big = [], {n: [] for n in NEEDLES}, 0, 0, 0
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fn in filenames:
            p = os.path.join(dirpath, fn)
            try:
                sz = os.path.getsize(p)
            except OSError:
                continue
            if sz > MAX_BYTES:
                skipped_big += 1
                continue
            try:
                with open(p, "rb") as f:
                    blob = f.read()
            except OSError:
                continue
            if b"\x00" in blob[:8192]:        # binary / image
                skipped_bin += 1
                continue
            scanned += 1
            txt = blob.decode("utf-8", errors="replace")
            if CONTROL in txt:
                control.append(p)
            for n in NEEDLES:
                if n in txt:
                    hits[n].append(p)

    print("=== scanned %d text files (skipped %d binary, %d oversized) ===" %
          (scanned, skipped_bin, skipped_big))
    print()
    if not control:
        print("  CONTROL FAILED: '%s' not found anywhere." % CONTROL)
        print("  The sweep is broken; treat every count below as void.")
        return 1
    print("=== positive control '%s' -> %d file(s) ===" % (CONTROL, len(control)))
    for p in control[:4]:
        print("   %s" % p.replace(ROOT + os.sep, ""))
    print("  CONTROL OK")
    print()
    for n in NEEDLES:
        files = hits[n]
        print("--- '%s' -> %d file(s) ---" % (n, len(files)))
        for p in files[:10]:
            rel = p.replace(ROOT + os.sep, "")
            try:
                txt = open(p, "r", encoding="utf-8", errors="replace").read()
            except OSError:
                continue
            for i, ln in enumerate(txt.splitlines()):
                if n in ln:
                    print("   %s:%d" % (rel, i + 1))
                    print("      %s" % ln.strip()[:130])
                    break
    return 0


if __name__ == "__main__":
    sys.exit(main())
