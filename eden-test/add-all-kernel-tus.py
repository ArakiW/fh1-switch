#!/usr/bin/env python3
"""Add every src/kernel TU to link-trace.sh's REBUILD list, and exclude the
matching prebuilt objects from the archive.

Why all of them: the guest->host import breadcrumb lives in
REX_TRACE_IMPORT_REACH, a macro in a header, so it only exists in translation
units this script recompiles. With xam_ui and xam_content added the ring
captured 10 calls -- anything the guest does between KeTlsSetValue and
XamShowDirtyDiscErrorUI that lives in a prebuilt kernel object was invisible,
and that is exactly the window we need to read.

Object naming: the prebuilt archive flattens the path under src/kernel with an
underscore, e.g. src/kernel/xam/xam_ui.cpp -> kernel_xam_xam_ui.o. The .o we
produce can use any name, but the grep -v must match the ARCHIVE's name or the
prebuilt member stays in and the two definitions race.
"""
import io
import os
import re

LINK = r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\generated\ladder\link-trace.sh"
SDK = r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\rexglue"
KERNEL = os.path.join(SDK, "src", "kernel")

# Already added by hand before this ran; leave their naming alone.
HAND_DONE = {
    "kernel/xboxkrnl/xboxkrnl_threading.cpp",
    "kernel/crt/threading.cpp",
    "kernel/xam/xam_ui.cpp",
    "kernel/xam/xam_content.cpp",
    "kernel/xboxkrnl/xboxkrnl_memory.cpp",
}


def archive_name(rel):
    """src/kernel/crt/file.cpp -> kernel_crt_file.o

    The archive keeps the top-level `kernel/` directory in the name; only the
    path under `src/` is flattened. Verified against the real listing:
    src/kernel/crt/threading.cpp -> kernel_crt_threading.o.
    """
    inner = rel[len("src/"):]
    return inner.replace("/", "_").replace(".cpp", ".o")


def main():
    entries = []
    for root, _dirs, files in os.walk(KERNEL):
        for name in sorted(files):
            if not name.endswith(".cpp"):
                continue
            rel = "src/kernel/" + os.path.relpath(
                os.path.join(root, name), KERNEL).replace("\\", "/")
            if rel[len("src/"):] in HAND_DONE:
                continue
            entries.append((archive_name(rel), rel))
    entries.sort()
    print(f"{len(entries)} kernel translation units to add")

    with io.open(LINK, "r", encoding="utf-8", newline="") as f:
        text = f.read()

    m = re.search(r'(REBUILD=".*?)([A-Za-z0-9_.]+\.o:src/[^"\n]*)"', text, re.S)
    if not m:
        raise SystemExit("FAIL: could not find the tail of REBUILD")
    add = [f"{o}:{s}\n" for o, s in entries if f"{o}:" not in text]
    print(f"REBUILD: adding {len(add)}")
    text = text[: m.end(2)] + "\n" + "".join(add).rstrip("\n") + text[m.end(2):]

    # The chain already ends with `) \`, which closes the $(ls ... ) list. More
    # filters have to go BEFORE that paren or the shell sees a stray `)`.
    lines = text.split("\n")
    anchor = None
    for i, line in enumerate(lines):
        if "grep -v 'kernel_xam_xam_content.o$'" in line:
            anchor = i
            break
    if anchor is None:
        raise SystemExit("FAIL: could not find the exclusion chain")
    excl = [o for o, _s in entries if f"'{o}'" not in text]
    print(f"excluding {len(excl)} prebuilt objects")
    cut = lines[anchor].rindex(")")
    head = lines[anchor][:cut].rstrip()
    lines[anchor] = head + "".join(f" \\\n    | grep -v '{o}'" for o in excl) + lines[anchor][cut:]
    text = "\n".join(lines)

    with io.open(LINK, "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print("link-trace.sh updated")


if __name__ == "__main__":
    main()
