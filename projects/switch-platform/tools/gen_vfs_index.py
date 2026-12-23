#!/usr/bin/env python3
"""Generate pre-built Switch SDMC VFS stat/directory index (FH1VFS01) for
sdmc:/switch/fh1/cache/vfs_index.bin from an extracted FH1 game_root tree.

Eliminates 2,400+ slow FAT32 microSD stat()/readdir() IPC roundtrips on even
the very first cold boot on Nintendo Switch, and enables O(1) RAM negative
probes for missing files inside game_root/.
"""

import argparse
import os
import pathlib
import struct
import sys

MAGIC = b"FH1VFS01"
WIN_EPOCH_OFFSET = 116444736000000000
DEFAULT_GAME_ROOT = pathlib.Path(r"E:\AI\FH1_SWITCH\.local\pinyon-shift\.local\game\base")
DEFAULT_OUT = pathlib.Path(r"E:\AI\FH1_SWITCH\out\fh1-switch-v0.9.5\vfs_index.bin")
DEFAULT_SDMC_PREFIX = "sdmc:/switch/fh1/game_root"


def unix_to_filetime(ts: float) -> int:
    sec = max(0, int(ts))
    return sec * 10_000_000 + WIN_EPOCH_OFFSET


def write_str(buf: bytearray, s: str) -> None:
    b = s.encode("utf-8")
    buf += struct.pack("<I", len(b))
    buf += b


def write_info(buf: bytearray, is_dir: bool, size: int,
               ctime: int, atime: int, mtime: int,
               parent_path: str, name: str) -> None:
    buf += struct.pack("<BQQQQ", 1 if is_dir else 0, size, ctime, atime, mtime)
    write_str(buf, parent_path)
    write_str(buf, name)


def build_index(game_root: pathlib.Path, sdmc_prefix: str, out_path: pathlib.Path) -> None:
    game_root = game_root.resolve()
    sdmc_prefix = sdmc_prefix.rstrip("/")
    if not (game_root / "default.xex").is_file():
        raise FileNotFoundError(f"default.xex not found under {game_root}")

    info_entries = {}  # full_sdmc_path -> tuple(is_dir, size, c, a, m, parent, name)
    dir_entries = {}   # dir_sdmc_path  -> list[tuple(...)]

    root_st = game_root.stat()
    root_parent = sdmc_prefix.rsplit("/", 1)[0]
    root_name = sdmc_prefix.rsplit("/", 1)[1]
    info_entries[sdmc_prefix] = (
        True, 0,
        unix_to_filetime(root_st.st_ctime),
        unix_to_filetime(root_st.st_atime),
        unix_to_filetime(root_st.st_mtime),
        root_parent, root_name,
    )

    for dirpath, dirnames, filenames in os.walk(game_root):
        # Skip Xbox 360 system update directory (never deployed to Switch)
        dirnames[:] = sorted(d for d in dirnames if d.lower() != "$systemupdate")
        filenames = sorted(filenames)

        rel = pathlib.Path(dirpath).relative_to(game_root)
        cur_sdmc = sdmc_prefix if rel == pathlib.Path(".") else f"{sdmc_prefix}/{rel.as_posix()}"
        children = []

        for d in dirnames:
            p = pathlib.Path(dirpath) / d
            st = p.stat()
            rec = (
                True, 0,
                unix_to_filetime(st.st_ctime),
                unix_to_filetime(st.st_atime),
                unix_to_filetime(st.st_mtime),
                cur_sdmc, d,
            )
            info_entries[f"{cur_sdmc}/{d}"] = rec
            children.append(rec)

        for fn in filenames:
            p = pathlib.Path(dirpath) / fn
            st = p.stat()
            rec = (
                False, int(st.st_size),
                unix_to_filetime(st.st_ctime),
                unix_to_filetime(st.st_atime),
                unix_to_filetime(st.st_mtime),
                cur_sdmc, fn,
            )
            info_entries[f"{cur_sdmc}/{fn}"] = rec
            children.append(rec)

        dir_entries[cur_sdmc] = children

    buf = bytearray()
    buf += MAGIC
    buf += struct.pack("<II", len(info_entries), len(dir_entries))
    for k in sorted(info_entries.keys()):
        write_str(buf, k)
        write_info(buf, *info_entries[k])
    for k in sorted(dir_entries.keys()):
        write_str(buf, k)
        vec = dir_entries[k]
        buf += struct.pack("<I", len(vec))
        for rec in vec:
            write_info(buf, *rec)

    out_path.parent.mkdir(parents=True, exist_ok=True)
    out_path.write_bytes(bytes(buf))
    print(f"OK vfs_index.bin: {len(buf):,d} B  info_entries={len(info_entries)}  dir_entries={len(dir_entries)}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--game-root", type=pathlib.Path, default=DEFAULT_GAME_ROOT)
    ap.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT)
    ap.add_argument("--prefix", default=DEFAULT_SDMC_PREFIX)
    args = ap.parse_args()
    build_index(args.game_root, args.prefix, args.out)
    return 0


if __name__ == "__main__":
    sys.exit(main())
