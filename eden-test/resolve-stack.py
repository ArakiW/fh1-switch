#!/usr/bin/env python3
"""
resolve-stack.py -- turn the heartbeat's guest stack lines into a call chain.

The heartbeat prints, per blocked thread, the stack words that fall in the
main image. Words that are actually return addresses into recompiled code name
a function; words that are locals or heap pointers resolve to nothing useful.
The image's code base is printed at boot, and the data segment sits below it,
so a single range check separates them.

Usage:
    python resolve-stack.py [crash.log] [--block N]
"""

import re
import subprocess
import sys
import os

HERE = os.path.dirname(os.path.abspath(__file__))
RESOLVER = os.path.join(HERE, "resolve-guest-addr.py")

DEFAULT_LOG = (
    r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo\user\sdmc\fh1_crash.log"
)
RE_STACK = re.compile(r"STACK\s+(?P<handle>[0-9A-Fa-f]{8})\s+sp=(?P<sp>[0-9A-Fa-f]{8}):(?P<body>.*)")
RE_PAIR = re.compile(r"\[(?P<slot>[0-9A-Fa-f]{8})\]=(?P<val>[0-9A-Fa-f]{8})")


def resolve(addr):
    try:
        out = subprocess.run([sys.executable, RESOLVER, "0x" + addr],
                             capture_output=True, text=True, timeout=60).stdout
    except Exception:
        return None
    m = re.search(r"EXACT match:.*?host=(sub_[0-9A-Fa-f]+)", out)
    if m:
        return m.group(1)
    m = re.search(r"containing: entry\[\d+\].*?host=(sub_[0-9A-Fa-f]+)", out)
    if m:
        return m.group(1) + "*"
    return None


def main():
    args = sys.argv[1:]
    block = -1
    if "--block" in args:
        i = args.index("--block")
        block = int(args[i + 1])
        del args[i:i + 2]
    path = args[0] if args else DEFAULT_LOG

    with open(path, "r", encoding="utf-8", errors="replace") as fh:
        lines = fh.read().splitlines()

    # The code base is printed at boot; without it, fall back to the value the
    # run has used all along.
    code_base = 0x823E0000
    for l in lines:
        m = re.search(r"code base (0x[0-9A-Fa-f]+)", l)
        if m:
            code_base = int(m.group(1), 16)
            break

    stack_lines = [l for l in lines if "STACK" in l]
    if not stack_lines:
        print("no STACK lines in %s" % path)
        return 2
    if block >= 0:
        stack_lines = [stack_lines[-1 - block]] if len(stack_lines) > block else stack_lines

    print("code base 0x%X   stack lines: %d" % (code_base, len(stack_lines)))
    print("")

    cache = {}
    for raw in stack_lines:
        m = RE_STACK.search(raw)
        if not m:
            continue
        handle = m.group("handle")
        sp = int(m.group("sp"), 16)
        words = [(int(p.group("slot"), 16), p.group("val")) for p in RE_PAIR.finditer(m.group("body"))]
        print("=== thread F%s  sp=%08X ===" % (handle, sp))
        for slot, val in words:
            v = int(val, 16)
            if v < code_base:
                kind = "below code base (image data / header)"
                name = None
            else:
                if val not in cache:
                    cache[val] = resolve(val)
                name = cache[val]
                kind = "CODE" if name else "in-image, not recompiled code"
            depth = (slot - sp) // 4
            if name:
                print("  r1+%-4d %s  %-20s" % (depth, val, name))
            else:
                print("  r1+%-4d %s  (%s)" % (depth, val, kind))
        print("")
    return 0


if __name__ == "__main__":
    sys.exit(main())
