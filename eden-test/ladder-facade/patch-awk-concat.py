#!/usr/bin/env python3
"""
Fix the read-back assertion for the __imp__xstart rename.

The assertion wrote:

    awk 'NF>=3 && $NF == "__imp__xstart_" m {c++} END {print c+0}'

`"literal" m` is Python-style concatenation. In awk it is not concatenation at
all -- juxtaposition is function-call syntax, so the expression does not mean
what it looks like and the assertion was looking for a name that could never
match. It then reported "ERROR: __imp__xstart_xmedia was not created" for a
rename that had in fact just been issued.

The correct awk idiom is to pass the composed name in with -v and compare
against that. Apply the same to the bare-name check.

Worth noting what went right here: the assertion refused to pass on a rename it
could not confirm, instead of reporting success. That is the behaviour to keep.
The bug was in the check, not in the thing being checked -- but the check had
to be fixed before its verdict could be trusted either way.
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\build-facades.sh"

OLD = '''  local renamed old_imp
  renamed=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk 'NF>=3 && $NF == "__imp__xstart_" m {c++} END {print c+0}')
  old_imp=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk 'NF>=3 && $NF == "__imp__xstart" {c++} END {print c+0}')
  echo "    __imp__xstart_$m defined: $renamed   bare __imp__xstart left: $old_imp"
  [ "$renamed" -gt 0 ] || { echo "    ERROR: __imp__xstart_$m was not created"; return 1; }
  [ "$old_imp" -eq 0 ] || { echo "    ERROR: bare __imp__xstart still defined ($old_imp)"; return 1; }'''

NEW = '''  # awk has no string concatenation. "literal" var is function-call syntax, not
  # concatenation, so pass the composed name in with -v and compare against it.
  local want renamed old_imp
  want="__imp__xstart_$m"
  renamed=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk -v want="$want" 'NF>=3 && $NF == want {c++} END {print c+0}')
  old_imp=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk 'NF>=3 && $NF == "__imp__xstart" {c++} END {print c+0}')
  echo "    $want defined: $renamed   bare __imp__xstart left: $old_imp"
  [ "$renamed" -gt 0 ] || { echo "    ERROR: $want was not created"; return 1; }
  [ "$old_imp" -eq 0 ] || { echo "    ERROR: bare __imp__xstart still defined ($old_imp)"; return 1; }'''


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    if OLD not in text:
        print("ERROR: anchor did not match")
        return 1
    text = text.replace(OLD, NEW, 1)
    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("patched:", PATH)
    return 0


if __name__ == "__main__":
    sys.exit(main())
