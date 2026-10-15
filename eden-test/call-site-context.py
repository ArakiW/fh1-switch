#!/usr/bin/env python3
"""
call-site-context.py -- name the function each call site lives in.

For every occurrence of a symbol call, walk backwards to the enclosing
DEFINE_REX_FUNC. The gap between a function header and the interesting line
is unbounded, so a fixed context window misses it; a decompiler's C output
puts a DEFINE_REX_FUNC at the top of every function and nothing inside one
looks like another.

Usage:
    python call-site-context.py <symbol> [--dir D] [--limit N]
"""

import argparse
import os
import re
import sys

RE_FUNC = re.compile(r"DEFINE_REX_FUNC\((\w+)\)")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("symbol")
    ap.add_argument("--dir", default=None)
    ap.add_argument("--limit", type=int, default=40)
    args = ap.parse_args()

    root = args.dir or os.path.dirname(os.path.abspath(__file__))
    default_dir = r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default"
    directory = args.dir or default_dir

    call = re.compile(re.escape(args.symbol) + r"\s*\(")
    found = 0
    for name in sorted(os.listdir(directory)):
        if not name.endswith(".cpp"):
            continue
        path = os.path.join(directory, name)
        with open(path, "r", encoding="utf-8", errors="replace") as fh:
            lines = fh.read().split("\n")
        for i, line in enumerate(lines):
            if not call.search(line):
                continue
            fn = "<unknown>"
            for j in range(i, -1, -1):
                m = RE_FUNC.search(lines[j])
                if m:
                    fn = m.group(1)
                    break
            # show a little of the call itself so the arguments are visible
            print("%s:%d  in %s" % (name, i + 1, fn))
            for k in range(max(0, i - 6), min(len(lines), i + 2)):
                print("      %s%5d: %s" % (">" if k == i else " ", k + 1, lines[k].strip()))
            print("")
            found += 1
            if found >= args.limit:
                print("(stopping at --limit %d)" % args.limit)
                return 0
    if not found:
        print("no direct call site of %s under %s" % (args.symbol, directory))
    return 0


if __name__ == "__main__":
    sys.exit(main())
