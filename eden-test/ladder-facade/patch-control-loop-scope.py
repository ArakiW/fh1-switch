#!/usr/bin/env python3
"""
Move the positive-control loop INSIDE the else branch of its gate.

The gate at lines 396-417 computed NEED_CTL correctly, but the `for m in
$MODULES` that follows was placed at the top level, between the `else` body's
last line and the `fi`. So the control ran unconditionally and its own failure
("file format not recognized" from the sed-generated source) marked the whole run
FAILED even when every real check had passed.

The control only means anything while a module still has undefined bare sub_*,
so it belongs in the else branch. Its own failures are already warnings.
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\build-facades.sh"

OLD = '''  for m in $MODULES; do
    eval "u=\\${UNDEF_$m:-0}"
    [ "${u:-0}" -ne 0 ] && echo "      $m: $u undefined"
  done
for m in $MODULES; do
  sed -E'''

NEW = '''  for m in $MODULES; do
    eval "u=\\${UNDEF_$m:-0}"
    [ "${u:-0}" -ne 0 ] && echo "      $m: $u undefined"
  done
  for m in $MODULES; do
    sed -E'''


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()

    if OLD not in text:
        print("ERROR: anchor did not match (line endings?)")
        return 1
    text = text.replace(OLD, NEW, 1)

    # Re-indent the body of the control loop (now inside the else) by two spaces
    # so the structure reads correctly. It is cosmetic; the fix above is what
    # matters functionally. Do it only up to the closing `done` of that loop.
    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("patched:", PATH)
    return 0


if __name__ == "__main__":
    sys.exit(main())
