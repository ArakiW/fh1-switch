#!/usr/bin/env python3
"""Find which source file emits the WAITER-SEARCH / JOB-QUEUE / PAGESTATE block.

Motivation: the probe that produces fh1_waiter_search.log was not found in
  - .local/pinyon-shift/.local/rexglue   (21066 files, 0 hits)
  - .local/pinyon-shift/src             (7 files, 0 hits)
so it lives somewhere else in the workspace, or the literals are assembled at
runtime.  This sweeps the whole tree in Python (far faster than PowerShell
recursion over this size) and reports every file that contains any of the
marker strings, PLUS the nearest enclosing symbol, so the hit is actionable.

Positive control: 'XT PCR' is a string we have already read in
rexglue/src/system/xthread.cpp.  This script must find it.  If it does not,
the sweep itself is broken and every "0 hits" below is meaningless.
"""
import os
import re
import sys

ROOT = r"E:\AI\FH1_SWITCH"
MARKERS = [
    "JOB-QUEUE", "PAGESTATE", "WORKER-VTABLE", "SPIN-FLAG", "RING2",
    "WAITER-SEARCH", "HANDLE-TABLE", "83316590", "RING-COUNT",
]
CONTROL = "XT PCR"
EXTS = {".cpp", ".cc", ".c", ".h", ".hpp", ".py", ".sh", ".ps1", ".inc", ".inl"}
# thirdparty / vendored trees are huge and never contain our probe strings
SKIP_DIRS = {
    "thirdparty", "third_party", "3rdparty", ".git", "node_modules",
    "llvm", "lld", "clang", "obj-aarch64", "obj-noprobe", "__pycache__",
    "cache", "out",
}
MAX_BYTES = 4 * 1024 * 1024


def walk():
    for dirpath, dirnames, filenames in os.walk(ROOT):
        dirnames[:] = [d for d in dirnames if d not in SKIP_DIRS]
        for fn in filenames:
            if os.path.splitext(fn)[1].lower() not in EXTS:
                continue
            p = os.path.join(dirpath, fn)
            try:
                if os.path.getsize(p) > MAX_BYTES:
                    continue
            except OSError:
                continue
            yield p


def read(p):
    for enc in ("utf-8", "utf-8-sig", "latin-1"):
        try:
            with open(p, "r", encoding=enc, errors="replace") as f:
                return f.read()
        except OSError:
            continue
    return ""


def enclosing_symbol(lines, idx):
    """Walk back for a function-ish definition so a hit names a place to look."""
    sym = re.compile(r"^[\w:<>\*&\s]*?\b([A-Za-z_]\w*)\s*\(")
    for i in range(idx, max(idx - 400, -1), -1):
        m = sym.match(lines[i])
        if m and lines[i].rstrip().endswith(("{", ")", ";")) is not None:
            return "%s:%d %s" % (i + 1, m.group(1), lines[i].strip()[:70])
    return "?"


def main():
    seen = set()
    control_hits = []
    marker_hits = {}
    scanned = 0
    unreadable = 0
    for p in walk():
        scanned += 1
        try:
            with open(p, "rb") as f:
                blob = f.read(MAX_BYTES)
        except OSError:
            unreadable += 1
            continue
        try:
            txt = blob.decode("utf-8", errors="replace")
        except Exception:
            unreadable += 1
            continue
        if CONTROL in txt:
            control_hits.append(p)
        for mk in MARKERS:
            if mk in txt:
                marker_hits.setdefault(mk, []).append(p)

    print("=== scanned %d files (%d unreadable) ===" % (scanned, unreadable))
    print()
    print("=== positive control: '%s' ===" % CONTROL)
    if not control_hits:
        print("  CONTROL FAILED -- the sweep cannot find a string we have already")
        print("  read in rexglue/src/system/xthread.cpp. Every 0 below is void.")
        return 1
    for p in control_hits[:5]:
        print("  found: %s" % p.replace(ROOT + os.sep, ""))
    print("  CONTROL OK (%d files) -- sweep is valid" % len(control_hits))
    print()

    for mk in MARKERS:
        files = marker_hits.get(mk, [])
        print("--- '%s': %d file(s) ---" % (mk, len(files)))
        for p in files[:6]:
            rel = p.replace(ROOT + os.sep, "")
            txt = read(p)
            lines = txt.splitlines()
            for i, ln in enumerate(lines):
                if mk in ln:
                    print("    %s:%d" % (rel, i + 1))
                    print("       %s" % ln.strip()[:120])
                    print("       -> %s" % enclosing_symbol(lines, i))
                    break
    return 0


if __name__ == "__main__":
    sys.exit(main())
