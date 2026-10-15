#!/usr/bin/env python3
"""
Patch eden-test/ladder-facade/build-facades.sh:

1. Add -Dxstart=xstart_<module> to BOTH the recomp-TU and host-table flag sets.
2. After each archive is created, weaken the module-independent register thunks.

Why (1): codegen names a module's entry point `xstart` in EVERY module, and the
name is not neutral. xmedia's is

    DEFINE_REX_FUNC(xstart) { ...; REX_TAIL_CALL(sub_880506A8); }

a tail call into that module's own first function; the main title's tail-calls a
different address. Linking all three collapses them into one symbol and sends
both facades' entry points into the title's code -- a guaranteed crash at module
load, not a subtle bug. A -D macro is the right tool: the token is expanded at
the call site before DEFINE_REX_FUNC's own parameter pasting, so the bare name
and the __imp__##name form are renamed together and stay consistent.

The same -D is required on the host-table compile, because
kHostTable_<m>.cpp references the bare `xstart` the blob recorded.

Why (2): the 472 __save*/__rest* thunks collide between all three modules. Their
bodies are pure register moves with no module constants at all, e.g.

    DEFINE_REX_FUNC(__savegprlr_22) { REX_FUNC_PROLOGUE();
        REX_STORE_U64(ctx.r1.u32 + -88, ctx.r22.u64); ... }

so one definition is correct for every module. They are weakened (not deleted,
and not swept up by --allow-multiple-definition) so the linker still errors on a
REAL collision such as two guest functions at the same address.
"""
import io
import re
import sys

PATH = r"E:\AI\FH1_SWITCH\eden-test\ladder-facade\build-facades.sh"

# The thunk families, and only those. `xstart` is deliberately absent.
THUNK_RE = re.compile(r"^__(?:save|rest)(?:fpr|gprlr|vmx)_\d+$")

XSTART_NOTE = """# -Dxstart=... is the one symbol that must NOT be shared between modules: each
  # module's entry point is a tail call into that module's own first function,
  # so collapsing the three into one sends both facades into the title's code.
  # The macro expands at the call site before DEFINE_REX_FUNC's parameter
  # pasting, so the bare name and the __imp__##name form are renamed together.
  # The host-table compile below needs the same -D: kHostTable_<m>.cpp
  # references the bare `xstart` the blob recorded.
"""


def patch_incs(text: str) -> str:
    out = text
    # recomp_inc: insert before the echo line inside that function.
    out = re.sub(
        r"(recomp_inc\(\) \{\n  local MGEN=\"\$GEN/\$1\"\n)(  echo \")",
        r"\1" + XSTART_NOTE.replace("\\", "\\\\") + r"\2",
        out,
        count=1,
    )
    out = out.replace(
        'echo "-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -march=armv8-a+crc+crypto',
        'echo "-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -Dxstart=xstart_$1 -march=armv8-a+crc+crypto',
        1,
    )
    out = out.replace(
        'echo "-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -DREXGLUE_BUILD_CONFIG=\\"Release\\" \\',
        'echo "-D__SWITCH__ -DSPDLOG_NO_TZ_OFFSET -Dxstart=xstart_$1 -DREXGLUE_BUILD_CONFIG=\\"Release\\" \\',
        1,
    )
    return out


def patch_archive(text: str) -> str:
    """Insert a weaken pass right after each `ar rcs "$A" ...` line."""
    m = re.search(r'^(\s*)aarch64-none-elf-ar rcs "\$A" "\$OUT/obj-\$m"/\*\.o \\$', text, re.M)
    if not m:
        return text
    # Find the end of that command (next line at lower indent / blank).
    tail_start = m.end()
    rest = text[tail_start:]
    nl = rest.find("\n")
    after_cmd = tail_start + nl + 1

    block = '''
# Weaken the module-independent register thunks.
#
# __savegprlr_N / __restfpr_N / __savevmx_N and friends are emitted per module but
# are pure register moves against ctx.r1 with no module constants, so a single
# definition is correct for all of them. Left strong they are 472 duplicate
# definitions across the three modules. Weakened, the main title's copies win and
# the facades' are discarded -- and a REAL collision (two guest functions at one
# address) still fails the link, which -Wl,--allow-multiple-definition would hide.
weaken_thunks() {
  local A="$1"
  local list
  list=$(aarch64-none-elf-nm --defined-only "$A" 2>/dev/null \\
    | awk 'NF>=3 {print $NF}' | sort -u \\
    | grep -E '^__(save|rest)(fpr|gprlr|vmx)_[0-9]+$' || true)
  local n=0
  for s in $list; do
    aarch64-none-elf-objcopy --weaken-symbol="$s" "$A" 2>/dev/null && n=$((n+1))
  done
  echo "    weakened $n register thunks in $(basename "$A")"
  [ "$n" -gt 0 ] || { echo "    WARNING: no thunks weakened -- check the nm filter"; return 1; }
}
weaken_thunks "$A"
'''
    return text[:after_cmd] + block + text[after_cmd:]


def main() -> int:
    with io.open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    before = text
    text = patch_incs(text)
    text = patch_archive(text)
    if text == before:
        print("ERROR: nothing changed -- the anchors did not match")
        return 1
    with io.open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("patched:", PATH)
    for line in text.splitlines():
        if "xstart" in line or "weaken_thunks" in line:
            print("   ", line.strip()[:110])
    return 0


if __name__ == "__main__":
    sys.exit(main())
