#!/usr/bin/env python3
"""
Widen weaken_thunks to cover the __imp__ forms, and widen its own verification
to cover them too.

The previous filter was

    ^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$

which matches `__savegprlr_22` but NOT `__imp____savegprlr_22` -- four leading
underscores plus the `__imp__` prefix. So the bare names were weakened and the
link moved on to the next error, which was `multiple definition of
__imp____savegprlr_22' and friends.

Worse, the read-back assertion used the SAME narrow regex, so it reported
"still strong: 0" and the whole module looked verified while the half that
actually still collided had never been examined. A gate that checks only what
it was written to check is worse than no gate: it converts "unknown" into
"pass".

Both the filter and the assertion now match either form:

    ^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$

`xstart` is still excluded on purpose. Its `__imp__xstart` variant is a real,
module-specific symbol and must NOT be weakened -- see the -Dxstart rename
above, which is the correct fix for it.
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\build-facades.sh"

PAIRS = [
    # the selection filter
    (r"""grep -E '^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$' || true)""",
     r"""grep -E '^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$' || true)"""),
    # the read-back assertion
    (r"""    | awk 'NF>=3 && $NF ~ /^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[TtDdBb]$/ {c++} END {print c+0}')""",
     r"""    | awk 'NF>=3 && $NF ~ /^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[TtDdBb]$/ {c++} END {print c+0}')"""),
]

COMMENT_OLD = """# __savegprlr_N / __restfpr_N / __savevmx_N and friends are emitted per module but
# are pure register moves against ctx.r1 with no module constants, so a single
# definition is correct for all of them. Left strong they are 472 duplicate
# definitions across the three modules. Weakened, the main title's copies win and
# the facades' are discarded -- and a REAL collision (two guest functions at one
# address) still fails the link, which -Wl,--allow-multiple-definition would hide."""

COMMENT_NEW = """# __savegprlr_N / __restfpr_N / __savevmx_N and friends are emitted per module but
# are pure register moves against ctx.r1 with no module constants, so a single
# definition is correct for all of them. Left strong they are hundreds of
# duplicate definitions across the three modules. Weakened, the main title's
# copies win and the facades' are discarded -- and a REAL collision (two guest
# functions at one address) still fails the link, which
# -Wl,--allow-multiple-definition would hide.
#
# BOTH name forms have to be covered: DEFINE_REX_FUNC emits the bare name AND
# __imp__##name, and the two are separate symbols in the object. Matching only
# `__save*` weakens the bare form, the link then fails on `__imp____save*`, and
# -- if the read-back assertion uses the same narrow regex -- the run reports
# itself clean while the half that still collides was never examined.
#
# `xstart` / `__imp__xstart` stay excluded on purpose: those are real,
# module-specific entry points and are renamed by -Dxstart above instead."""


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    missing = []
    for old, new in PAIRS:
        if old not in text:
            missing.append(old[:70])
            continue
        text = text.replace(old, new, 1)
    if COMMENT_OLD in text:
        text = text.replace(COMMENT_OLD, COMMENT_NEW, 1)
    else:
        missing.append("comment block")
    if missing:
        print("ERROR: these anchors did not match:")
        for m in missing:
            print("   ", m)
        return 1
    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("patched:", PATH)
    for line in text.splitlines():
        if "save|rest" in line:
            print("   ", line.strip()[:120])
    return 0


if __name__ == "__main__":
    sys.exit(main())
