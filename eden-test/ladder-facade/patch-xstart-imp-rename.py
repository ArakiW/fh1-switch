#!/usr/bin/env python3
"""
Rename the __imp__ form of xstart per module, in the archive.

The -Dxstart=xstart_<module> flag renames the BARE name only. It cannot
possibly rename the __imp__ form, and the reason is worth writing down:

    #define DECLARE_REX_FUNC(name) REX_EXTERN(name); REX_EXTERN(__imp__##name)

A macro parameter that is an operand of ## is substituted UNEXPANDED. So
DECLARE_REX_FUNC(xstart) substitutes the literal token `xstart`, the paste
produces `__imp__xstart`, and a token produced by ## is never re-scanned for
macro expansion. `-D__imp__xstart=...` would not fire either -- there is no
expansion pass on the pasted result.

I asserted the opposite earlier in this build and the link proved it. The
observable half of the claim was right (the bare name did get renamed, and
`xstart_xmedia` is defined in the archive); the mechanism was wrong.

So this is an objcopy job, not a compile-flag job:

    objcopy --redefine-sym=__imp__xstart=__imp__xstart_<module> <archive>

It is safe to do per archive rather than per object because the weak forwarder
that references __imp__xstart and the body of __imp__xstart are emitted by the
SAME DEFINE_REX_FUNC in the SAME recomp .cpp, so they live in the same member
and objcopy rewrites the internal relocation with it. Verified by a read-back
assertion: after the rename the archive must define __imp__xstart_<module> and
must NOT define a bare __imp__xstart.
"""
import io
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\build-facades.sh"

OLD_ARGS = '''  local args=()
  for s in $list; do args+=("--weaken-symbol=$s"); done
  aarch64-none-elf-objcopy "${args[@]}" "$A" \\
    || { echo "    objcopy --weaken-symbol failed on $(basename "$A")"; return 1; }
  echo "    weakened $n register thunks in $(basename "$A")"
'''

NEW_ARGS = '''  local args=()
  for s in $list; do args+=("--weaken-symbol=$s"); done
  # xstart's __imp__ form cannot be renamed with -D: a ## operand is substituted
  # unexpanded and the pasted token is never re-scanned. See the note in
  # patch-xstart-imp-rename.py. Safe per archive: the weak forwarder that
  # references __imp__xstart and the body itself come from the same
  # DEFINE_REX_FUNC in the same recomp .cpp, so both are in one member.
  args+=("--redefine-sym=__imp__xstart=__imp__xstart_$2")
  aarch64-none-elf-objcopy "${args[@]}" "$A" \\
    || { echo "    objcopy failed on $(basename "$A")"; return 1; }
  echo "    weakened $n register thunks + renamed __imp__xstart in $(basename "$A")"
'''

OLD_SIG = '''weaken_thunks() {
  local A="$1"
  local list'''
NEW_SIG = '''weaken_thunks() {
  local A="$1"
  local m="$2"
  local list'''

OLD_CALL = 'weaken_thunks "$A" || fail "$m: thunk weakening failed"'
NEW_CALL = 'weaken_thunks "$A" "$m" || fail "$m: thunk weakening failed"'

OLD_ASSERT = '''  [ "$still_strong" -eq 0 ] || { echo "    ERROR: $still_strong thunks are still strong"; return 1; }
}'''
NEW_ASSERT = '''  [ "$still_strong" -eq 0 ] || { echo "    ERROR: $still_strong thunks are still strong"; return 1; }

  # And the rename, read back rather than assumed.
  local renamed old_imp
  renamed=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk 'NF>=3 && $NF == "__imp__xstart_" m {c++} END {print c+0}')
  old_imp=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk 'NF>=3 && $NF == "__imp__xstart" {c++} END {print c+0}')
  echo "    __imp__xstart_$m defined: $renamed   bare __imp__xstart left: $old_imp"
  [ "$renamed" -gt 0 ] || { echo "    ERROR: __imp__xstart_$m was not created"; return 1; }
  [ "$old_imp" -eq 0 ] || { echo "    ERROR: bare __imp__xstart still defined ($old_imp)"; return 1; }
}'''


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    missing = []
    for old, new in [(OLD_SIG, NEW_SIG), (OLD_ARGS, NEW_ARGS),
                     (OLD_CALL, NEW_CALL), (OLD_ASSERT, NEW_ASSERT)]:
        if old not in text:
            missing.append(old.splitlines()[0][:70])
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
