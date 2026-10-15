#!/usr/bin/env python3
"""repair-link-trace-grep-chain.py -- rebuild the archive-exclusion chain in
link-trace.sh from a single authoritative list.

The chain has been hand-patched several times and lost its closing paren, which
bash reports as "unexpected EOF while looking for matching `)'" at the end of the
file -- an error with no useful line number.  Recomputing it from one list makes
that class of damage impossible.

xthread.cpp is deliberately NOT in the list: recompiling it drops
XThread::Reenter / XThread::SelfSuspend / IsReentryTraceEnabled, which the SDK
only defines for WIN32/LINUX/MAC and the Switch port never provides.
"""
import re
import sys

PATH = (r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated"
        r"\ladder\link-trace.sh")

# TUs rebuilt from source and substituted into the link.
REBUILT = [
    "system_runtime.o",
    "system_xmemory.o",
    "core_memory_posix.o",
    "core_mman_switch.o",
    "core_filesystem_posix.o",
    "filesystem_devices_host_path_device.o",
    "core_mapped_memory_posix.o",
    "system_xex_module.o",
    "system_user_module.o",
    "system_kernel_state.o",
    "system_xthread.o",
]
# Recompiled from source but NOT present in sdk-obj, so it never needs excluding
# from the archive -- it only has to appear on the link line.
NEW_ONLY = ["system_xthread_switch.o"]


def main():
    with open(PATH, "r", encoding="utf-8", newline="") as f:
        text = f.read()
    if "\r\n" in text:
        text = text.replace("\r\n", "\n")
    lines = text.split("\n")

    start = next((i for i, l in enumerate(lines)
                  if l.startswith('NOGPL="$OUT/librexglue-nogpl.a"')), None)
    if start is None:
        print("FAIL: NOGPL= assignment not found")
        return 1
    end = next((i for i in range(start + 1, len(lines))
                if lines[i].startswith('GUEST="$OUT/librexguest-noinit.a"')), None)
    if end is None:
        print("FAIL: GUEST= assignment not found")
        return 1

    rebuilt = ['aarch64-none-elf-ar rcs "$NOGPL" \\',
               "    $(ls sdk-obj/*.o | grep -v 'graphics_plugin_main.o$' \\"]
    for i, name in enumerate(REBUILT):
        tail = " \\" if i + 1 < len(REBUILT) else ")"
        rebuilt.append(f"    | grep -v '{name}$'{tail}")
    lines[start + 1:end] = rebuilt

    # The link line must list every rebuilt object, and must NOT reference an
    # object we no longer build.  Both halves went missing during hand-patching.
    LINK_OUT = {
        "system_runtime.o": '"$OUT/system_runtime_marks.o"',
        "system_xmemory.o": '"$OUT/system_xmemory_marks.o"',
        "core_memory_posix.o": '"$OUT/core_memory_posix_switch.o"',
        "core_mman_switch.o": '"$OUT/core_mman_switch.o"',
        "core_filesystem_posix.o": '"$OUT/core_filesystem_posix.o"',
        "filesystem_devices_host_path_device.o": '"$OUT/host_path_device.o"',
        "core_mapped_memory_posix.o": '"$OUT/core_mapped_memory_posix.o"',
        "system_xex_module.o": '"$OUT/system_xex_module.o"',
        "system_user_module.o": '"$OUT/system_user_module.o"',
        "system_kernel_state.o": '"$OUT/system_kernel_state.o"',
        "system_xthread.o": '"$OUT/system_xthread.o"',
    }
    objs = [LINK_OUT[n] for n in REBUILT] + [f'"$OUT/{n}"' for n in NEW_ONLY]
    line_idx = next((i for i, l in enumerate(lines)
                     if '"$OUT/system_xex_module.o"' in l and "start-group" not in l
                     and "-o " not in l), None)
    if line_idx is None:
        # Current link-trace.sh derives the link objects from $REBUILD
        # (OBJS="" then a loop), so there is no hand-written list to fix.
        print("no hand-written link object list; relying on $REBUILD")
    else:
        lines[line_idx] = "  " + " ".join(objs) + " \\"
        print(f"link object list rebuilt at line {line_idx + 1}:")
        print(f"   {lines[line_idx].strip()}")

    with open(PATH, "w", encoding="utf-8", newline="") as f:
        f.write("\n".join(lines))

    print("rebuilt grep chain:")
    for l in lines[start:end]:
        print(f"   {l}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
