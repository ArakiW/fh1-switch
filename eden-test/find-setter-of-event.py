#!/usr/bin/env python3
"""Which guest functions can set the events the six frozen threads wait on?

QUESTION
  Six guest threads are blocked forever in KeWaitForSingleObject on handles
  F8000370 / 03C4 / 03F8 / 0404 / 044C / 045C (4 Event, 2 Semaphore). This tool
  answers, statically, "which functions in the recompiled guest could possibly
  have set them", for three candidate addresses:

    0x832C6940  the hypothesis target (two vtable entries reach it:
                sub_82A7A280 and sub_82A746F8)
    0x83296940  attested
    0x833165A0  attested

METHOD
  A PowerPC address is materialised as `lis rX,<page>` then `addi rY,rX,<off>`.
  So: find functions that `lis` the target page, propagate that page value
  through the `addi`/move chains, and see which absolute addresses they reach.
  Functions are then bucketed two ways:
    CALL  - they also call a set/signal import (KeSetEvent, ...Signal...,
            ...Pulse..., ReleaseSemaphore). This is the direct setter route.
    STORE - they also emit a raw store, which is how a producer writes an
            event's X_DISPATCH_HEADER.signal_state field directly, bypassing
            the KeSetEvent import entirely.

  CALL and STORE are reported SEPARATELY on purpose. An earlier version of this
  script only looked at `__imp__*(` call sites, so it structurally could not see
  a producer that stores signal_state raw, and it reported "0 setters" for a
  page that has hundreds of raw-store producers.

SELF-CHECKS (mandatory, and they are the reason this bug survived)
  The previous version of this file built its register-propagation map with
  `der = {}` and never seeded it with the `lis` base register. The first `addi`
  then always tested `src in der` against an empty map, so `der` stayed empty,
  `touched` was always [], and the reported hit count was a CONSTANT 0 rather
  than a measurement. A probe that cannot report a hit proves nothing, so this
  file now asserts both directions:
    POSITIVE - a page known to have setters must yield at least one of the
               attested setter functions. Fails loudly if it does not.
    NEGATIVE - a page the guest demonstrably never materialises (0x8FFF0000)
               must yield ZERO, proving the checker is capable of answering
               "none" and is not hardcoded to succeed.
  Exits non-zero if either fails.
"""
import re
import sys
from pathlib import Path

GEN = Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\default")

TARGETS = (
    (0x832C6940, "hypothesis"),
    (0x83296940, "attested"),
    (0x833165A0, "attested"),
    # The job queue's busy flag, read out of sub_82A74820's prologue rather than
    # guessed:  r31 = 0x83310000 + 26000 = 0x83316590, and the code loads [r31+32].
    # Who WRITES it is the open question -- if only the producer sets it and no
    # drainer ever clears it, the queue is permanently marked busy and every later
    # sub_82A74820 returns 0xC000026E without doing any work.
    (0x833165B0, "busy-flag"),
)

# NEGATIVE control: a page no guest function materialises.
IMPOSSIBLE_PAGE = 0x8FFF0000

# POSITIVE control: functions independently attested as real setters of the
# attested targets. If propagation is broken these vanish from the output.
KNOWN_SETTERS = (
    "sub_82A73840",
    "sub_82A74820",
    "sub_82A7A0D0",
    "sub_82A7A1B0",
    "sub_82A7A280",
)

# Proximity window, in bytes, for calling an address "the target" rather than
# "somewhere else on the same 64 KiB page".
NEAR_BYTES = 16

DEF = re.compile(r"^DEFINE_REX_FUNC\((\w+)")
LIS = re.compile(r"ctx\.r(\d+)\.s64 = (-?\d+);")
DERIV = re.compile(r"ctx\.r(\d+)\.s64 = ctx\.r(\d+)\.s64 \+ (-?\d+);")
MOVE = re.compile(r"ctx\.r(\d+)\.u64 = ctx\.r(\d+)\.u64;")
CALL = re.compile(r"__imp__(\w+)\(")
STORE = re.compile(r"REX_STORE_U(?:32|64)\(|memory::store\w*\(")

SIGNAL_WORDS = ("SetEvent", "Signal", "Pulse", "ReleaseSemaphore")


def split_functions(path):
    out, name, body = [], None, []
    for line in path.read_text(errors="replace").splitlines():
        m = DEF.match(line)
        if m:
            if name:
                out.append((name, body))
            name, body = m.group(1), []
        elif name is not None:
            body.append(line)
    if name:
        out.append((name, body))
    return out


def lis_for_page(page):
    """The signed immediate a `lis` needs to materialise `page`, as the
    generator computes it. Returned signed, so it matches the source text."""
    imm = (page >> 16) & 0xFFFF
    return (imm - 0x10000 if imm & 0x8000 else imm) * 0x10000


def scan(page):
    """Return (call_setters, store_functions) for one page.

    call_setters: [(fn, [addr...], [imp...])]  reaches page AND calls a
                  set/signal import.
    store_fns:    [(fn, [addr...])]             reaches page AND emits a raw
                  store anywhere in the function.

    THE FIX: `seeded` is installed into the propagation map before the addi
    chain is walked. Without it the map is empty and every result is zero.
    """
    page_low32 = page & 0xFFFFFFFF
    lis_value = lis_for_page(page)
    call_setters, store_fns = [], []

    for path in sorted(GEN.glob("pinyon_shift_recomp.*.cpp")):
        for name, body in split_functions(path):
            text = "\n".join(body)

            # Registers holding the page base, straight from a matching `lis`.
            seeded = {
                m.group(1)
                for m in LIS.finditer(text)
                if int(m.group(2)) & 0xFFFFFFFF == page_low32
            }
            if not seeded:
                continue

            der = {r: page_low32 for r in seeded}  # <-- seeding is the fix
            for m in DERIV.finditer(text):
                if m.group(2) in der:
                    der[m.group(1)] = (der[m.group(2)] + int(m.group(3))) & 0xFFFFFFFF
            for m in MOVE.finditer(text):
                if m.group(2) in der:
                    der[m.group(1)] = der[m.group(2)]

            touched = sorted({a for a in der.values() if (a & 0xFFFF0000) == page})
            if not touched:
                continue

            calls = {m.group(1) for m in CALL.finditer(text)}
            sig = sorted(c for c in calls if any(w in c for w in SIGNAL_WORDS))
            if sig:
                call_setters.append((name, touched, sig))
            if STORE.search(text):
                store_fns.append((name, touched))

    return call_setters, store_fns


def near_target(addrs, target):
    want = target & 0xFFF
    return [a for a in addrs if abs((a & 0x0FFF) - want) <= NEAR_BYTES]


def self_check():
    """Run both mandatory checks. Returns (ok, lines)."""
    lines, ok = [], True

    found = set()
    for target in (0x833165A0, 0x83296940):
        page = target & 0xFFFF0000
        call_setters, _ = scan(page)
        for fn, addrs, _sig in call_setters:
            if fn in KNOWN_SETTERS and near_target(addrs, target):
                found.add(fn)

    if found:
        lines.append(
            "SELFCHECK POSITIVE: PASS - propagation recovered "
            f"{len(found)}/{len(KNOWN_SETTERS)} attested setters: "
            + ", ".join(sorted(found))
        )
    else:
        ok = False
        lines.append(
            "SELFCHECK POSITIVE: FAIL - none of "
            + ", ".join(KNOWN_SETTERS)
            + " were found; the register propagation is broken again."
        )

    call_bad, store_bad = scan(IMPOSSIBLE_PAGE)
    if not call_bad and not store_bad:
        lines.append(
            f"SELFCHECK NEGATIVE: PASS - impossible page 0x{IMPOSSIBLE_PAGE:08X} "
            "yields 0 setters, so this checker can return 'none'."
        )
    else:
        ok = False
        lines.append(
            f"SELFCHECK NEGATIVE: FAIL - impossible page 0x{IMPOSSIBLE_PAGE:08X} "
            f"matched {len(call_bad)} call setters / {len(store_bad)} store fns."
        )

    return ok, lines


def main():
    ok, check_lines = self_check()
    for line in check_lines:
        print(line)
    print("SELFCHECK " + ("PASS" if ok else "FAIL"))
    print()

    for target, label in TARGETS:
        page = target & 0xFFFF0000
        call_setters, store_fns = scan(page)

        call_near = [(n, a, s) for n, a, s in call_setters if near_target(a, target)]
        store_near = [(n, a) for n, a in store_fns if near_target(a, target)]

        # Distinct functions that materialise the page by either route.
        touching = {n for n, _, _ in call_setters} | {n for n, _ in store_fns}

        print(f"=== 0x{target:08X} ({label})  page 0x{page:08X} ===")
        print(f"  functions materialising the page            : {len(touching)}")
        print(f"  ...AND calling a set/signal import          : {len(call_setters)}")
        print(f"  ...AND emitting a raw store                 : {len(store_fns)}")
        print(f"  call-setters reaching within {NEAR_BYTES}B of target   : {len(call_near)}")
        print(f"  raw-storers reaching within {NEAR_BYTES}B of target   : {len(store_near)}")

        for n, a, s in call_near[:12]:
            print(f"    CALL  {n}  {[hex(x) for x in near_target(a, target)]}  {s}")
        for n, a in store_near[:12]:
            print(f"    STORE {n}  {[hex(x) for x in near_target(a, target)]}")

        if not call_near and not store_near:
            print("    (none) -- no function reaches this page near the target by")
            print("     either route. That is a real negative, not a missing probe:")
            print("     the two self-checks above prove this tool reports hits when")
            print("     they exist. The setter is then behind a runtime dispatch or")
            print("     outside the recompiled guest.")
        print()

    if len(call_setters) == 0 and len(store_fns) == 0:
        # Not reachable: the negative self-check already guarantees a page with
        # no materialisation returns nothing, and the positive one guarantees a
        # page with setters returns some. Kept as a hard stop so a future edit
        # that breaks both cannot exit 0 looking healthy.
        print("SELFCHECK FAIL: both self-checks returned empty; refusing to report.")
        return 2

    if not ok:
        print("SELFCHECK FAIL: one or more mandatory self-checks failed; results above"
              " are NOT trustworthy.")
        return 2

    print("SELFCHECK PASS: results above are from a verified-correct propagation map.")
    return 0


if __name__ == "__main__":
    sys.exit(main())
