#!/usr/bin/env python3
"""Audit printf-style call sites in the FH1 probe sources against their arguments.

Motivation: fh1_worker_vtable_dump shipped a call with SIX %-conversions and
only FIVE arguments for 533 heartbeats. Every value on the line was shifted one
slot and the sixth read stack garbage. The comment directly above it already
claimed the bug was fixed -- the diagnosis was written down and the code never
changed, so the next reader trusted the comment.

This script reads the real source rather than a transcribed copy, because a
transcribed copy is exactly the kind of thing that drifts.

Usage:  python fmtarg-audit.py [path-to-source ...]
Exit 0 if every audited call site balances, 1 otherwise.
"""
import io
import os
import re
import sys

DEFAULT_SOURCES = [
    r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_waiter_search.cpp",
    r"E:/AI/FH1_SWITCH/projects/nro-slimming/src/fh1_switch_main_extdata.cpp",
]

# A call is: NAME( "literal" ["literal"]* , arg, arg, ... )
# Adjacent string literals MUST be joined before counting. C++ concatenates
# them, so "a %u" "b %u" is ONE format string with two conversions. A parser
# that only captures the first literal sees the second literal's text as
# arguments and invents a mismatch on every multi-line message -- which is
# exactly how a false-positive machine gets ignored.
CALL_RE = re.compile(
    r"\b(?P<fn>[A-Za-z_][A-Za-z0-9_]*)\s*\(\s*"
    r"(?P<lit>(?:\"(?:[^\"\\]|\\.)*\"\s*)+)"
    r"(?P<args>.*?)\)\s*;",
    re.S,
)

STR_LIT_RE = re.compile(r"\"((?:[^\"\\]|\\.)*)\"", re.S)


def join_literals(lit_blob):
    """Concatenate a run of adjacent string literals the way the compiler does."""
    parts = STR_LIT_RE.findall(lit_blob)
    return "".join(parts), len(parts)


def parse_conversions(fmt):
    out = []
    i, n = 0, len(fmt)
    while i < n:
        if fmt[i] != "%":
            i += 1
            continue
        if i + 1 < n and fmt[i + 1] == "%":
            i += 2
            continue
        j = i + 1
        while j < n and fmt[j] in "-+ #0":
            j += 1
        while j < n and (fmt[j].isdigit() or fmt[j] == "*"):
            j += 1
        if j < n and fmt[j] == ".":
            j += 1
            while j < n and (fmt[j].isdigit() or fmt[j] == "*"):
                j += 1
        while j < n and fmt[j] in "hlLqjzt":
            j += 1
        if j >= n:
            out.append((len(out), fmt[i:], "TRUNCATED"))
            break
        conv = fmt[j]
        kind = {"s": "string", "d": "int", "i": "int", "u": "uint", "x": "hex",
                "X": "HEX", "f": "float", "F": "FLOAT", "p": "ptr",
                "c": "char", "e": "exp", "g": "gen"}.get(conv, "other:" + conv)
        out.append((len(out), fmt[i:j + 1], kind))
        i = j + 1
    return out


def split_top_level(text):
    """Split an argument list on commas that are not inside (), [] or a string."""
    parts, depth, cur, i, n = [], 0, [], 0, len(text)
    quote = None
    while i < n:
        c = text[i]
        if quote:
            cur.append(c)
            if c == "\\":
                if i + 1 < n:
                    cur.append(text[i + 1])
                    i += 2
                    continue
            elif c == quote:
                quote = None
            i += 1
            continue
        if c in "\"'":
            quote = c
            cur.append(c)
        elif c in "([{":
            depth += 1
            cur.append(c)
        elif c in ")]}":
            if depth == 0:
                break
            depth -= 1
            cur.append(c)
        elif c == "," and depth == 0:
            parts.append("".join(cur).strip())
            cur = []
        else:
            cur.append(c)
        i += 1
    tail = "".join(cur).strip()
    if tail:
        parts.append(tail)
    return [p for p in parts if p]


def strip_comments_and_strings_keep_calls(src):
    """Blank out comments so a commented-out call cannot be audited."""
    out = []
    i, n = 0, len(src)
    while i < n:
        if src.startswith("//", i):
            j = src.find("\n", i)
            if j < 0:
                break
            out.append(" " * (j - i))
            i = j
            continue
        if src.startswith("/*", i):
            j = src.find("*/", i + 2)
            j = n if j < 0 else j + 2
            out.append("".join(ch if ch == "\n" else " " for ch in src[i:j]))
            i = j
            continue
        out.append(src[i])
        i += 1
    return "".join(out)


def audit(path):
    with io.open(path, "r", encoding="utf-8-sig", errors="replace") as f:
        src = f.read()
    src = strip_comments_and_strings_keep_calls(src)
    findings = []
    checked = 0
    for m in CALL_RE.finditer(src):
        fn = m.group("fn")
        fmt, nlits = join_literals(m.group("lit"))
        args = split_top_level(m.group("args"))
        if "%" not in fmt:
            continue
        convs = parse_conversions(fmt)
        if not convs:
            continue
        # Skip obvious forward declarations / attribute-ish noise.
        if fn in ("printf", "fprintf", "snprintf", "vsnprintf", "Wsf"):
            # Wsf and friends wrap our own helpers; still audit them the same way.
            pass
        checked += 1
        line = src.count("\n", 0, m.start()) + 1
        findings.append((line, fn, fmt, args, convs, nlits))
    return checked, findings


def main():
    paths = sys.argv[1:] or DEFAULT_SOURCES
    total_checked = 0
    bad = 0
    for path in paths:
        if not os.path.exists(path):
            print("SKIP (missing): " + path)
            continue
        checked, findings = audit(path)
        total_checked += checked
        print("")
        print("=== " + os.path.basename(path) + " : " + str(checked) + " printf-style call(s) ===")
        for line, fn, fmt, args, convs, nlits in findings:
            n_conv, n_arg = len(convs), len(args)
            tag = "OK  " if n_conv == n_arg else "BAD "
            if n_conv != n_arg:
                bad += 1
            multi = " (+%d lit)" % (nlits - 1) if nlits > 1 else ""
            print("  " + tag + "line %-6d %s%s : %d conversion(s) vs %d argument(s)"
                  % (line, fn, multi, n_conv, n_arg))
            if n_conv != n_arg:
                print("        fmt: " + fmt.replace("\n", "\\n"))
                for idx, full, kind in convs:
                    bound = args[idx] if idx < n_arg else "<<MISSING>>"
                    print("          %-6s %-8s <- %s" % (full, kind, bound))
    print("")
    print("checked %d call site(s); %d MISMATCHED" % (total_checked, bad))
    print("RESULT: " + ("FAIL" if bad else "PASS"))
    return 1 if bad else 0


if __name__ == "__main__":
    sys.exit(main())