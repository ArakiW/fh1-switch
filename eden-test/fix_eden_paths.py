#!/usr/bin/env python3
"""Repoint Eden's absolute paths at the current (ASCII) install location.

Eden 0.2.1 in portable mode stores nand/sdmc/load/dump/tas and various
screenshot/roms paths as ABSOLUTE paths inside the ini files.  After the
install is moved those values go stale, which is what produced the
"nand/sdmc/load/dump/tas is not a directory" errors in earlier sessions.

This rewrites every occurrence of an old `<anything>/Eden-Windows-v0.2.1-pgo`
prefix to the live directory.  Operates on bytes so no encoding round-trip
can mangle the surrounding text.
"""
import re
import sys
from pathlib import Path

ROOT = Path(r"E:\AI\FH1_SWITCH\tools\Eden-Windows-v0.2.1-pgo")
CFG = ROOT / "user" / "config"
BASE = "E:/AI/FH1_SWITCH/tools/Eden-Windows-v0.2.1-pgo"

# matches   E:/AI/<any chars>/Eden-Windows-v0.2.1-pgo   (slashes or backslashes)
PREFIX = re.compile(rb"E:[\\/][^\"\r\n]*?Eden-Windows-v0\.2\.1-pgo")

# the five directory keys must be forced even if their old value somehow
# lost the trailing component
FORCE = {
    b"nand_directory": BASE + "/user/nand",
    b"sdmc_directory": BASE + "/user/sdmc",
    b"load_directory": BASE + "/user/load",
    b"dump_directory": BASE + "/user/dump",
    b"tas_directory": BASE + "/user/tas",
}
FORCE_RE = re.compile(
    rb"(?m)^(" + b"|".join(FORCE) + rb")=.*$"
)


def main() -> int:
    if not CFG.is_dir():
        print(f"FAIL: no config dir at {CFG}")
        return 1
    total = 0
    for ini in sorted(CFG.glob("*.ini")):
        raw = ini.read_bytes()
        before = raw
        n = len(PREFIX.findall(raw))
        raw = PREFIX.sub(BASE.encode(), raw)

        forced = 0
        if ini.name == "sdl2-config.ini":
            def _sub(m: "re.Match[bytes]") -> bytes:
                nonlocal forced
                forced += 1
                return m.group(1) + b"=" + FORCE[m.group(1)].encode()
            raw = FORCE_RE.sub(_sub, raw)

        if raw != before:
            ini.write_bytes(raw)
            print(f"patched {ini.name}: {n} prefix hits, {forced} forced keys")
            total += n + forced
        else:
            print(f"clean   {ini.name}")
    print(f"TOTAL rewrites: {total}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
