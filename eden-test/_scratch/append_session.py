#!/usr/bin/env python3
"""Byte-level append to the FH1 session log.

Rules for this project's session doc:
  - append only, never rewrite
  - UTF-8, NO BOM
  - pure LF line endings
  - verify encoding/line-endings before and after

Run:  python append_session.py <fragment-file>
"""
import io
import os
import sys

DOC = r"E:/AI/FH1_SWITCH/docs/FH1-SESSION-2026-10-05-evening.md"


def probe(path):
    with open(path, "rb") as f:
        raw = f.read()
    return {
        "bytes": len(raw),
        "bom": raw[:3] == b"\xef\xbb\xbf",
        "crlf": raw.count(b"\r\n"),
        "bare_cr": raw.count(b"\r") - raw.count(b"\r\n"),
        "lf": raw.count(b"\n"),
        "lines": raw.count(b"\n"),
    }


def main():
    if len(sys.argv) < 2:
        print("usage: append_session.py <fragment-file>")
        return 2
    frag = sys.argv[1]

    before = probe(DOC)
    print("=== BEFORE ===")
    for k, v in before.items():
        print("  %-8s %s" % (k, v))

    with io.open(frag, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    # normalise to pure LF and guarantee the fragment starts on a fresh line
    text = text.replace("\r\n", "\n").replace("\r", "\n")
    if not text.startswith("\n"):
        text = "\n" + text
    payload = text.encode("utf-8")

    mode = "ab" if before["bytes"] and before["bytes"] > 0 else "wb"
    # if the file does not already end with a newline, add one first
    with open(DOC, "rb") as f:
        tail = f.read()[-1:]
    prefix = b"" if (not before["bytes"] or tail == b"\n") else b"\n"

    with open(DOC, "ab") as f:
        f.write(prefix + payload)
        f.flush()
        os.fsync(f.fileno())

    after = probe(DOC)
    print("=== AFTER ===")
    for k, v in after.items():
        print("  %-8s %s" % (k, v))

    added = after["bytes"] - before["bytes"]
    expected = len(prefix) + len(payload)
    print("=== CHECK ===")
    print("  added=%d expected=%d %s" % (added, expected, "OK" if added == expected else "MISMATCH"))
    print("  bom introduced: %s" % ("YES - BAD" if after["bom"] and not before["bom"] else "no"))
    print("  crlf introduced: %d" % (after["crlf"] - before["crlf"]))
    print("  bare_cr introduced: %d" % (after["bare_cr"] - before["bare_cr"]))
    print("  lf added: %d" % (after["lf"] - before["lf"]))

    bad = []
    if added != expected:
        bad.append("byte count mismatch")
    if after["bom"] and not before["bom"]:
        bad.append("BOM introduced")
    if after["crlf"] != before["crlf"]:
        bad.append("CRLF introduced")
    if after["bare_cr"] != before["bare_cr"]:
        bad.append("bare CR introduced")
    if bad:
        print("  RESULT: FAIL -> %s" % "; ".join(bad))
        return 1
    print("  RESULT: PASS")
    return 0


if __name__ == "__main__":
    sys.exit(main())