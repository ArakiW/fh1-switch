#!/usr/bin/env python3
"""
Widen the driver's own symbol checks to cover the __imp__ forms as well.

Same defect as in build-facades.sh: the checks filtered on

    ^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$

which cannot see `__imp____savegprlr_22`. The previous run therefore printed
"strong thunks left: 0" for both modules while the link was in fact failing on
exactly those symbols. This is the third time in this build that a verification
step was narrower than the thing it was verifying.

xstart stays excluded: `xstart_<module>` is a real, renamed, module-specific
entry point, and a count that includes it would not be a thunk count anyway.
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\rebuild-facades-and-link.sh"

REPLACEMENTS = [
    # strong-thunk check
    ("""    | awk 'NF>=3 && $NF ~ /^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[TtDdBb]$/ {c++} END {print c+0}' | tee -a "$LOG\"""",
     """    | awk 'NF>=3 && $NF ~ /^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[TtDdBb]$/ {c++} END {print c+0}' | tee -a "$LOG\""""),
    # weak-thunk count
    ("""    | awk 'NF>=3 && $NF ~ /^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[WV]$/ {c++} END {print c+0}' | tee -a "$LOG\"""",
     """    | awk 'NF>=3 && $NF ~ /^(__imp__)?__(save|rest)(fpr|gprlr|vmx)_[0-9]+$/ && $(NF-1) ~ /^[WV]$/ {c++} END {print c+0}' | tee -a "$LOG\""""),
]

LABEL_OLD = '  say -n "    strong thunks left (want 0): "'
LABEL_NEW = '  say -n "    strong thunks left, bare+__imp__ (want 0): "'
WEAK_OLD = '  say -n "    weak thunks: "'
WEAK_NEW = '  say -n "    weak thunks, bare+__imp__: "'

# Also: the guest-function count must include __imp__sub_*, otherwise it can
# report >0 while every bare reference is broken.
GUEST_OLD = """    | awk 'NF>=3 && $NF ~ /^sub_8[89]/ {c++} END {print c+0}' | tee -a "$LOG\""""
GUEST_NEW = """    | awk 'NF>=3 && $NF ~ /^(__imp__)?sub_8[89]/ {c++} END {print c+0}' | tee -a "$LOG\""""
GUEST_LABEL_OLD = '  say -n "    guest functions (bare sub_8x, want >0): "'
GUEST_LABEL_NEW = '  say -n "    guest functions (sub_8x bare+__imp__, want >0): "'


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    missing = []
    for old, new in REPLACEMENTS + [(GUEST_OLD, GUEST_NEW)]:
        if old not in text:
            missing.append(old.splitlines()[0][:80])
            continue
        text = text.replace(old, new, 1)
    for old, new in [(LABEL_OLD, LABEL_NEW), (WEAK_OLD, WEAK_NEW),
                     (GUEST_LABEL_OLD, GUEST_LABEL_NEW)]:
        if old not in text:
            missing.append(old.strip()[:80])
            continue
        text = text.replace(old, new, 1)
    if missing:
        print("ERROR: these anchors did not match:")
        for m in missing:
            print("   ", m)
        return 1
    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("patched:", PATH)
    return 0


if __name__ == "__main__":
    sys.exit(main())
