#!/usr/bin/env python3
"""Prove the truncation diagnosis before changing code.

Two claims to check, both about the OLD pattern that shipped and got cut off
mid-row in the fnwatch run:

  1. snprintf returns the WOULD-BE length, not the bytes written, so an
     accumulate-into-one-buffer loop advances `off` past the end.
  2. Once `off >= cap`, the `if (off < cap)` guard around the TOTAL line
     SKIPS it -- so the block loses the total as well as the tail rows, and
     the next section starts, looking like a complete report.

And the claim that the NEW pattern (one emit per row, per-row cap, explicit
"needs N bytes" refusal) cannot truncate or drop a row.
"""
import io
import sys


def snprintf_into(buf, off, cap, text):
    """Model C snprintf(buf+off, cap-off, ...).

    Returns the WOULD-BE length (C semantics), writes at most cap-off bytes.
    Returns (would_be, bytes_actually_written, new_off_if_clamped).
    """
    would_be = len(text) + 1  # +1 for the \n
    if off >= cap:
        return would_be, 0, off
    remaining = cap - off
    written = min(would_be, remaining)
    buf[off:off + written] = list(text[:written])
    # In C, off advances by the RETURN value (would_be), NOT by written.
    return would_be, written, off + would_be


def old_pattern(rows, cap, total_line):
    buf = [" "] * cap
    off = 0
    truncated_rows = []
    for i, row in enumerate(rows):
        would_be, written, off = snprintf_into(buf, off, cap, row)
        if written < would_be:
            truncated_rows.append(i)
    # TOTAL line, guarded exactly as the old code guarded it
    total_printed = off < cap
    if total_printed:
        snprintf_into(buf, off, cap, total_line)
    return "".join(buf), total_printed, truncated_rows, off


def new_pattern(rows, cap, total_line):
    """One emit per row. A row is emitted in full or refused loudly."""
    emitted, refused = [], []
    for i, row in enumerate(rows):
        if len(row) + 1 <= cap:
            emitted.append(row)
        else:
            refused.append((i, len(row) + 1))
    emitted.append(total_line)
    return emitted, refused


def main():
    rows = [
        "  %-14s entries=%-9u %s" % (
            "sub_82A7%04X" % i, i * 1000,
            "note for function %d with a fairly long descriptive comment that runs on" % i,
        )
        for i in range(14)
    ]
    total_line = "  fn_watch_total=123456  rows=14"
    full = sum(len(r) + 1 for r in rows) + len(total_line) + 1

    print("FN-WATCH block, 14 rows + total = %d bytes of content" % full)
    longest = max(len(r) + 1 for r in rows)
    print("longest single row = %d bytes\n" % longest)

    print("=== OLD: accumulate into char fw[1024], then one emit ===")
    out, total_printed, trunc, final_off = old_pattern(rows, 1024, total_line)
    print("  rows truncated mid-write : %s" % (trunc if trunc else "none"))
    print("  TOTAL line printed       : %s" % total_printed)
    print("  off ended at             : %d  (cap 1024)" % final_off)
    print("  tail actually shipped    : %r" % out[-56:])
    verdict1 = bool(trunc) and not total_printed
    print("  VERDICT: reproduces the observed defect = %s" % verdict1)
    if not verdict1:
        print("  ** DIAGNOSIS DID NOT REPRODUCE -- do not 'fix' on this basis. **")
        return 1

    print()
    print("=== NEW: one emit per row, per-row cap 320 ===")
    emitted, refused = new_pattern(rows, 320, total_line)
    print("  rows emitted in full     : %d / %d" % (len(emitted) - 1, len(rows)))
    print("  rows refused (too wide)  : %s" % (refused if refused else "none"))
    print("  TOTAL line present       : %s" % any("fn_watch_total" in e for e in emitted))
    verdict2 = not refused and any("fn_watch_total" in e for e in emitted)
    print("  VERDICT: no row can truncate another, total survives = %s" % verdict2)
    if not verdict2:
        return 1

    print()
    print("=== POSITIVE CONTROL: a deliberately over-wide row must be refused, not shipped ===")
    fat = ["  " + "x" * 400]  # 402 bytes > 320
    emitted2, refused2 = new_pattern(fat, 320, "  total=1")
    print("  refused: %s" % (refused2 if refused2 else "NONE -- cap is not being enforced"))
    verdict3 = bool(refused2)
    print("  VERDICT: over-wide row is refused loudly instead of truncated = %s" % verdict3)

    print()
    print("OVERALL: %s" % ("PASS" if (verdict1 and verdict2 and verdict3) else "FAIL"))
    return 0 if (verdict1 and verdict2 and verdict3) else 1


if __name__ == "__main__":
    sys.exit(main())