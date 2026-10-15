#!/usr/bin/env python3
"""Flip Eden's [Debugging] forensic switches on.

Eden ships every one of these off. The gdbstub in particular is the only way to
get a real instruction pointer for a guest that faults (Eden logs the bad
access but does not stop, and guest printf never reaches the log).

Operates on bytes; the ini has no BOM.
"""
import re
import sys
from pathlib import Path

INI = Path(
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\config\sdl2-config.ini"
)

WANT = {
    b"use_gdbstub": b"true",
    b"gdbstub_port": b"6543",
    b"use_debug_asserts": b"true",
    b"enable_fs_access_log": b"true",
    b"dump_nso": b"true",
    b"use_speed_limit": b"false",       # run flat out, we are not measuring fps
    b"use_multi_core": b"true",
    b"memory_layout_mode": b"0",
}

# Sections beyond [Debugging].  The decisive one is
# cpuopt_ignore_memory_aborts: while it is true, Eden logs "Unmapped Read64"
# and keeps going, which is exactly why the fault never produced a backtrace.
WANT_ELSEWHERE = {
    b"cpuopt_ignore_memory_aborts": b"false",
    b"cpuopt_fastmem": b"false",
    b"cpuopt_fastmem_exclusives": b"false",
    b"cpuopt_recompile_exclusives": b"false",
    b"log_filter": b'"*:Trace"',
    b"flush_line": b"true",
}


def _set_in_section(raw: bytes, section: bytes, want: dict) -> tuple:
    start = raw.find(b"[" + section + b"]")
    if start == -1:
        return raw, []
    nxt = raw.find(b"\n[", start)
    end = len(raw) if nxt == -1 else nxt + 1
    head, sec, tail = raw[:start], raw[start:end], raw[end:]
    changed = []
    for key, val in want.items():
        pat = re.compile(rb"(?m)^" + re.escape(key) + rb"=(?!default=).*$")
        new_line = key + b"=" + val
        m = pat.search(sec)
        if m:
            if m.group(0) != new_line:
                changed.append(
                    f"[{section.decode()}] {key.decode()}: "
                    f"{m.group(0).split(b'=', 1)[1].decode()} -> {val.decode()}"
                )
                sec = pat.sub(new_line, sec)
        else:
            # NOTE: sec already ends with the newline that preceded the next
            # section header, so the appended block must supply its OWN trailing
            # newline or the next "[Section]" gets glued onto the last value.
            if not sec.endswith(b"\n"):
                sec += b"\n"
            sec = sec + new_line + b"\n"
            changed.append(f"[{section.decode()}] {key.decode()}: (absent) -> {val.decode()}")
    return head + sec + tail, changed


def main() -> int:
    raw = INI.read_bytes()
    if b"[Debugging]" not in raw:
        print("FAIL: no [Debugging] section")
        return 1

    raw, changed = _set_in_section(raw, b"Debugging", WANT)
    for sec in (b"Cpu", b"Miscellaneous"):
        subset = {
            k: v
            for k, v in WANT_ELSEWHERE.items()
            # log_filter / flush_line live in [Miscellaneous], not [Cpu];
            # writing them into [Cpu] just creates duplicate keys.
            if not (sec == b"Cpu" and k in (b"log_filter", b"flush_line"))
        }
        raw, more = _set_in_section(raw, sec, subset)
        changed += more

    INI.write_bytes(raw)
    print("patched:")
    for c in changed:
        print("  " + c)
    if not changed:
        print("  (already in desired state)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
