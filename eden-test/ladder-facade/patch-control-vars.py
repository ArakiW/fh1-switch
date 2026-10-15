#!/usr/bin/env python3
"""
Initialise the control's result variables when the control is skipped.

The 4b control is now gated on the real test failing. When it is skipped,
CTLPULLED_<m> / CTLDIMP_<m> are never assigned, and section 10 reads them with
a bare `eval "cp=$CTLPULLED_$m"` -- which under `set -u` is a fatal unbound
variable, not a missing metric. That is what stopped the last run.

Set them to the literal word "skipped" in the skip branch so the report prints
`members pulled=skipped` and says plainly that there is nothing to report,
rather than a misleading 0 (which would read as "the control pulled nothing",
i.e. a failure).
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\build-facades.sh"

OLD = '''if [ "$NEED_CTL" -eq 0 ]; then
  echo "  SKIPPED - the real host-table link resolved every bare sub_*."
  echo "  This control exists to explain a FAILURE of that link; there is none to explain."
else'''

NEW = '''if [ "$NEED_CTL" -eq 0 ]; then
  echo "  SKIPPED - the real host-table link resolved every bare sub_*."
  echo "  This control exists to explain a FAILURE of that link; there is none to explain."
  # Section 10 still reads these. Leaving them unset turns the report into a
  # fatal unbound-variable error under `set -u`; setting them to 0 would read
  # as "the control pulled nothing", i.e. as a failure. Say "skipped".
  for m in $MODULES; do
    eval "CTLPULLED_$m=skipped"
    eval "CTLDIMP_$m=skipped"
  done
else'''

# The report line also needs to tolerate a non-numeric value.
OLD_RPT = '  echo "  $m CONTROL (table names __imp__sub_*) : members pulled=${cp:-0}  __imp__sub_* defined=${ci:-0}"'
NEW_RPT = '  echo "  $m CONTROL (table names __imp__sub_*) : members pulled=${cp:-skipped}  __imp__sub_* defined=${ci:-skipped}"'


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    if OLD not in text:
        print("ERROR: the skip branch did not match")
        return 1
    text = text.replace(OLD, NEW, 1)
    if OLD_RPT not in text:
        print("ERROR: the control report line did not match")
        return 1
    text = text.replace(OLD_RPT, NEW_RPT, 1)
    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("patched:", PATH)
    return 0


if __name__ == "__main__":
    sys.exit(main())
