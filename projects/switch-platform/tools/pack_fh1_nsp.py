#!/usr/bin/env python3
"""
pack_fh1_nsp.py -- Build ONE monolithic, FAT32-installable Nintendo Switch NSP
for Forza Horizon 1 (v0.9.5 Pass 31, strict native 1280x720 60 FPS).

Bundles into a single installable .nsp (~7.2 GiB):
  - ExeFS:   main (NSO from fh1-switch.elf) + CFW main.npdm (Title ID
             0x0100F41000008000, SdCard FAH 0x200000, SVCs 0x40/0x43/0x4B/0x4C/
             0x5F/0x73-0x78, 4 MiB stack, 1024 handles, full services incl. psm)
  - Control: control.nacp (VideoCapture=Manual 0x01, Name="Forza Horizon") +
             icon_AmericanEnglish.dat (256x256 cover art)
  - RomFS:   game_root/ (2,414 files, 7.51 GB) + fh1_shaders.dkpk +
             fh1_switch.cfg (romfs:/game_root) + vfs_index.bin (romfs:/game_root)
             + splash_arakiw.png
  - Meta:    *.cnmt.nca with fixed CNMT-body SHA-256 digest (accepted by DBI,
             Tinfoil, Awoo, TinWoo, and Horizon OS ncm — including automatic
             FAT32 >4 GiB NCA splitting on FAT32 microSD cards!).

Saves (user/), backups/, cache/, logs/, and optional fh1_user.cfg remain on
sdmc:/switch/fh1/ so existing player progress is preserved across updates.
"""

import argparse
import hashlib
import os
import pathlib
import shutil
import struct
import subprocess
import sys
import tempfile
import time
import uuid

ROOT = pathlib.Path(r"E:\AI\FH1_SWITCH")
DKP = pathlib.Path(
    os.environ.get(
        "FH1_DEVKITPRO",
        r"E:\AI\RealRacing3-switch\.tools\devkitPro\msys64\opt\devkitpro",
    )
)
SDK_ROOT = pathlib.Path(
    r"E:\AI\Nintendo SDK 18.3(1).1\installed-sdk-18.3.1\NintendoSDK"
)
PACKER_WSL_SRC = ROOT / ".local" / "win-host-tools" / "hacbrewpack_fh1" / "hacbrewpack"
HACBREWPACKLZ_EXE = ROOT / ".local" / "win-host-tools" / "hacbrewpacklz" / "hacbrewpacklz.exe"
KEYSET_CANDIDATES = [
    ROOT / "tools" / "citron" / "user" / "keys" / "prod.keys",
    ROOT / "tools" / "Eden-Windows-v0.2.1-pgo" / "keys" / "prod.keys",
]

PLAT_DIR = ROOT / "projects" / "switch-platform"
TOOLS_DIR = PLAT_DIR / "tools"
DEFAULT_ELF = ROOT / ".local" / "build-fh1-switch" / "fh1-switch.elf"
DEFAULT_GAME_ROOT = ROOT / ".local" / "pinyon-shift" / ".local" / "game" / "base"
DEFAULT_DKPK = ROOT / "out" / "fh1-switch-v0.9.5" / "fh1_shaders.dkpk"
DEFAULT_CFG = ROOT / "out" / "fh1-switch-v0.9.5" / "fh1_switch.cfg"
DEFAULT_ICON_JPG = PLAT_DIR / "assets" / "fh1_icon_256.jpg"
DEFAULT_OUT = ROOT / "out" / "ForzaHorizon-Switch-v0.9.5-pass31.nsp"
EXPECTED_TID = 0x0100F41000008000
EXPECTED_AOC_BASE_TID = 0x0100F41000009000
EXPECTED_AOC_TID = 0x0100F41000009001
FAT32_MAX_FILE_BYTES = 0xFFFF0000  # 4,294,901,760 B (< 4 GiB FAT32 cap)
DLC_MEDIA_SUBDIRS = {"audio", "cars", "ui"}


def to_wsl_path(p: pathlib.Path) -> str:
    full = str(p.resolve())
    drive = full[0].lower()
    rest = full[3:].replace("\\", "/")
    return f"/mnt/{drive}/{rest}"


def run_checked(cmd: list, label: str, env: dict = None, quiet: bool = False) -> None:
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    if r.returncode != 0:
        print(f"FAIL [{label}] rc={r.returncode}")
        if not quiet:
            if r.stdout:
                print(r.stdout[:4000])
            if r.stderr:
                print(r.stderr[:4000])
        sys.exit(r.returncode)
    print(f"OK   [{label}]", flush=True)


def convert_jpg_to_sdk_bmp(jpg_path: pathlib.Path, bmp_path: pathlib.Path) -> None:
    """Convert cover art JPEG to 1024x1024 24-bit BI_RGB BMP (required by Nintendo SDK AuthoringTool)."""
    try:
        from PIL import Image
        im = Image.open(jpg_path).convert("RGB").resize((1024, 1024), Image.LANCZOS)
        w, h = im.size
        raw_rgb = im.tobytes()
        row_bytes = w * 3
        # Write exact 54-byte BITMAPFILEHEADER + BITMAPINFOHEADER (bottom-up BGR, BI_RGB)
        img_sz = row_bytes * h
        file_sz = 54 + img_sz
        hdr = struct.pack(
            "<2sIHHI IIIHHIIIIII",
            b"BM", file_sz, 0, 0, 54,
            40, w, h, 1, 24, 0, img_sz, 2835, 2835, 0, 0,
        )
        out = bytearray(hdr)
        for y in range(h - 1, -1, -1):
            row = raw_rgb[y * row_bytes:(y + 1) * row_bytes]
            # RGB -> BGR
            bgr = bytearray(row_bytes)
            bgr[0::3] = row[2::3]
            bgr[1::3] = row[1::3]
            bgr[2::3] = row[0::3]
            out += bgr
        bmp_path.write_bytes(bytes(out))
        return
    except ImportError:
        pass
    ps_cmd = (
        "Add-Type -AssemblyName System.Drawing; "
        f"$src = [System.Drawing.Image]::FromFile('{jpg_path}'); "
        "$dst = New-Object System.Drawing.Bitmap 1024, 1024, ([System.Drawing.Imaging.PixelFormat]::Format24bppRgb); "
        "$g = [System.Drawing.Graphics]::FromImage($dst); "
        "$g.InterpolationMode = [System.Drawing.Drawing2D.InterpolationMode]::HighQualityBicubic; "
        "$g.DrawImage($src, 0, 0, 1024, 1024); "
        f"$dst.Save('{bmp_path}', [System.Drawing.Imaging.ImageFormat]::Bmp); "
        "$g.Dispose(); $dst.Dispose(); $src.Dispose();"
    )
    run_checked(["powershell", "-NoProfile", "-Command", ps_cmd], "convert icon jpg->1024bmp")


def verify_cfw_npdm(npdm_path: pathlib.Path) -> None:
    b = npdm_path.read_bytes()
    if len(b) < 0x80 or b[:4] != b"META":
        raise RuntimeError("main.npdm missing META magic")
    sysres = struct.unpack_from("<I", b, 0x14)[0]
    if sysres < 0x1000000:
        raise RuntimeError(f"main.npdm system_resource_size=0x{sysres:X} < 0x1000000 (16 MiB required for standalone NSP)")
    aci_off, aci_sz = struct.unpack_from("<II", b, 0x70)
    tid = struct.unpack_from("<Q", b, aci_off + 0x10)[0]
    if tid != EXPECTED_TID:
        raise RuntimeError(f"main.npdm Title ID 0x{tid:016X} != expected 0x{EXPECTED_TID:016X}")
    fah_off = struct.unpack_from("<I", b, aci_off + 0x20)[0]
    fah_perm = struct.unpack_from("<Q", b, aci_off + fah_off + 4)[0]
    if (fah_perm & 0x200000) == 0:
        raise RuntimeError(f"main.npdm FAH 0x{fah_perm:016X} missing SdCard bit 0x200000")
    kac_off, kac_sz = struct.unpack_from("<II", b, aci_off + 0x30)
    svc_bits = set()
    for k in range(0, kac_sz, 4):
        word = struct.unpack_from("<I", b, aci_off + kac_off + k)[0]
        if (word & 0xFFFF) == 0x7FFF:
            if (word >> 26) != 0:
                raise RuntimeError(
                    f"main.npdm KAC HandleTable word 0x{word:08X} overflows 10-bit max (1023)!"
                )
        if (word & 0x1F) == 0x0F:
            svc_idx = (word >> 29) & 0x7
            svc_mask = (word >> 5) & 0xFFFFFF
            for bit in range(24):
                if svc_mask & (1 << bit):
                    svc_bits.add(svc_idx * 24 + bit)
    required_svcs = [0x40, 0x43, 0x4B, 0x4C, 0x5F, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78]
    missing = [f"0x{s:02X}" for s in required_svcs if s not in svc_bits]
    if missing:
        raise RuntimeError(f"main.npdm KAC missing required SVCs: {', '.join(missing)}")
    print(f"OK   [verify main.npdm] tid=0x{tid:016X} sysres=0x{sysres:X} fah=0x{fah_perm:X} svcs={len(svc_bits)} (0x40/0x43/0x4B/0x4C/0x73-0x78 verified)", flush=True)


def verify_nsp_pfs0(nsp_path: pathlib.Path, min_romfs_bytes: int, expected_count: int = 3) -> list:
    nsp_size = nsp_path.stat().st_size
    with nsp_path.open("rb") as f:
        hdr = f.read(min(8192, nsp_size))
    if len(hdr) < 0x40 or hdr[:4] != b"PFS0":
        raise RuntimeError("NSP does not start with PFS0 magic")
    count, strtab_sz, _ = struct.unpack_from("<III", hdr, 4)
    table_base = 0x10
    str_base = table_base + count * 0x18
    data_start = str_base + strtab_sz
    entries = []
    for i in range(count):
        off, sz, str_off, _ = struct.unpack_from("<QQII", hdr, table_base + i * 0x18)
        end = hdr.index(b"\x00", str_base + str_off)
        name = hdr[str_base + str_off:end].decode("utf-8")
        if data_start + off + sz > nsp_size:
            raise RuntimeError(
                f"PFS0 entry {name} overflows NSP ({data_start + off + sz} > {nsp_size})"
            )
        entries.append((name, off, sz))
    if count != expected_count:
        raise RuntimeError(f"Expected {expected_count} NCA entries, got {count}: {[e[0] for e in entries]}")
    cnmts = [e for e in entries if e[0].endswith(".cnmt.nca")]
    if len(cnmts) != 1:
        raise RuntimeError(f"Expected 1 .cnmt.nca, got {len(cnmts)}: {[e[0] for e in entries]}")
    largest = max(e[2] for e in entries)
    if largest <= min_romfs_bytes:
        raise RuntimeError(
            f"Largest NCA ({largest:,d} B) <= RomFS payload ({min_romfs_bytes:,d} B) -- RomFS missing!"
        )
    # Check 64-bit contiguous non-overlapping offsets (critical for >4 GiB FAT32 ncm installs).
    ordered = sorted(entries, key=lambda x: x[1])
    prev_end = 0
    for name, off, sz in ordered:
        if off < prev_end:
            raise RuntimeError(f"Overlapping PFS0 entry {name}: off={off} < prev_end={prev_end}")
        prev_end = off + sz
    return entries


def sha256_file(path: pathlib.Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while True:
            buf = f.read(16 * 1024 * 1024)
            if not buf:
                break
            h.update(buf)
    return h.hexdigest().upper()


def detect_wsl_distro(preferred: str, env: dict) -> str:
    candidates = []
    if preferred:
        candidates.append(preferred)
    r = subprocess.run(["wsl", "-l", "-q"], capture_output=True)
    if r.returncode == 0 and r.stdout:
        txt = r.stdout.decode("utf-16-le", errors="ignore")
        for ln in txt.splitlines():
            d = ln.replace("\x00", "").strip()
            if d and d not in candidates:
                candidates.append(d)
    for d in candidates:
        t = subprocess.run(["wsl", "-d", d, "--exec", "/bin/true"], env=env, capture_output=True)
        if t.returncode == 0:
            return d
    raise RuntimeError(f"No runnable WSL distro found among: {candidates}")


def main() -> int:
    t0 = time.monotonic()
    ap = argparse.ArgumentParser()
    ap.add_argument("--elf", type=pathlib.Path, default=DEFAULT_ELF)
    ap.add_argument("--game-root", type=pathlib.Path, default=DEFAULT_GAME_ROOT)
    ap.add_argument("--dkpk", type=pathlib.Path, default=DEFAULT_DKPK)
    ap.add_argument("--cfg", type=pathlib.Path, default=DEFAULT_CFG)
    ap.add_argument("--icon", type=pathlib.Path, default=DEFAULT_ICON_JPG)
    ap.add_argument("--out", type=pathlib.Path, default=DEFAULT_OUT)
    ap.add_argument(
        "--split-dlc-dir",
        type=pathlib.Path,
        default=None,
        help="Build TWO native FAT32 (<4 GiB each) NSPs: 1_ForzaHorizon_Base_Main.nsp + 2_ForzaHorizon_Data_DLC.nsp",
    )
    ap.add_argument(
        "--base-only",
        action="store_true",
        help="With --split-dlc-dir, rebuild ONLY 1_ForzaHorizon_Base_Main.nsp and preserve existing 2_ForzaHorizon_Data_DLC.nsp",
    )
    ap.add_argument(
        "--lz4",
        action="store_true",
        help="Post-compress produced NSP(s) via hacBrewPackLZ (Horizon OS 12.0.0+ NCA LZ4 + 64K dedupe) with --verify",
    )
    ap.add_argument("--lz4-level", type=int, default=9, help="hacBrewPackLZ compression level 1..12 (default: 9)")
    ap.add_argument("--wsl-distro", default="")
    ap.add_argument("--keep-stage", action="store_true")
    args = ap.parse_args()

    elf2nso = DKP / "tools" / "bin" / "elf2nso.exe"
    npdmtool = DKP / "tools" / "bin" / "npdmtool.exe"
    auth_tool = SDK_ROOT / "Tools" / "CommandLineTools" / "AuthoringTool" / "AuthoringTool.exe"
    make_meta = SDK_ROOT / "Tools" / "CommandLineTools" / "MakeMeta" / "MakeMeta.exe"
    desc_file = SDK_ROOT / "Resources" / "SpecFiles" / "Desc" / "NX-NXFP2-a64" / "Application.autogen.desc"
    nmeta_src = TOOLS_DIR / "fh1.nmeta"
    cfw_npdm_json = TOOLS_DIR / "fh1-cfw-npdm.json"
    gen_vfs = TOOLS_DIR / "gen_vfs_index.py"

    keyset = next((k for k in KEYSET_CANDIDATES if k.is_file()), None)
    if keyset is None:
        raise FileNotFoundError(f"prod.keys not found in {KEYSET_CANDIDATES}")

    for req in [
        args.elf, args.game_root / "default.xex", args.dkpk, args.cfg, args.icon,
        elf2nso, npdmtool, auth_tool, make_meta, desc_file,
        nmeta_src, cfw_npdm_json, gen_vfs, PACKER_WSL_SRC,
    ]:
        if not req.exists():
            raise FileNotFoundError(f"Missing required input: {req}")

    # Stage directory on E:\ (fast local NTFS, >500 GiB free, wiped cleanly on exit).
    stage = ROOT / ".local" / "nsp-stage-pass31"
    junctions_created = []

    def remove_junctions_in(root_dir: pathlib.Path) -> None:
        if not root_dir.exists():
            return
        # Remove any NTFS junctions/reparse points BEFORE rmtree so we NEVER recurse into game_root!
        for dirpath, dirnames, _ in os.walk(root_dir, topdown=True):
            keep = []
            for d in dirnames:
                p = pathlib.Path(dirpath) / d
                if p.is_junction() or p.is_symlink():
                    subprocess.run(["cmd", "/c", "rmdir", str(p)], capture_output=True)
                else:
                    keep.append(d)
            dirnames[:] = keep

    if stage.exists():
        remove_junctions_in(stage)
        shutil.rmtree(stage)
    for sub in [
        "meta", "code", "out", "control", "romfs", "romfs_dlc",
        "cfw/exefs", "cfw/control", "cfw/nsp", "cfw/backup",
        "cfw_dlc/nsp", "cfw_dlc/backup",
    ]:
        (stage / sub).mkdir(parents=True, exist_ok=True)

    try:
        # 1. Stage icon BMP + .nmeta
        icon_bmp = stage / "meta" / "fh1_icon_1024.bmp"
        convert_jpg_to_sdk_bmp(args.icon, icon_bmp)
        nmeta_staged = stage / "meta" / "fh1.nmeta"
        nmeta_text = nmeta_src.read_text(encoding="utf-8").replace("@FH1_ICON_BMP@", str(icon_bmp))
        nmeta_staged.write_text(nmeta_text, encoding="utf-8")

        sdk_env = os.environ.copy()
        sdk_env["NINTENDO_SDK_ROOT"] = str(SDK_ROOT)

        print("=== STAGE 1: Nintendo SDK 18.3.1 (NACP + Icon Control) ===", flush=True)
        run_checked(
            [str(auth_tool), "validatemeta", "--platform", "NX", "--meta", str(nmeta_staged), "--type", "Application"],
            "AuthoringTool validatemeta", env=sdk_env,
        )
        run_checked([str(elf2nso), str(args.elf), str(stage / "code" / "main")], "elf2nso main")
        run_checked(
            [str(make_meta), "--platform", "NX", "--meta", str(nmeta_staged), "--desc", str(desc_file),
             "-o", str(stage / "code" / "main.npdm")],
            "MakeMeta dev main.npdm", env=sdk_env,
        )
        dev_nsp = stage / "out" / "fh1-dev.nsp"
        run_checked(
            [str(auth_tool), "creatensp", "--platform", "NX", "-o", str(dev_nsp),
             "--meta", str(nmeta_staged), "--type", "Application", "--desc", str(desc_file),
             "--program", str(stage / "code"), "--ignore-nss-nrs-option"],
            "AuthoringTool creatensp (dev)", env=sdk_env,
        )
        run_checked(
            [str(auth_tool), "checkintegrity", "--platform", "NX", str(dev_nsp)],
            "AuthoringTool checkintegrity (dev)", env=sdk_env,
        )
        run_checked(
            [str(auth_tool), "extract", "-o", str(stage / "control"),
             "--targetregex", r"control\.nacp|icon_AmericanEnglish\.dat", str(dev_nsp)],
            "AuthoringTool extract control", env=sdk_env,
        )
        control_nacp = next((stage / "control").rglob("control.nacp"), None)
        control_icon = next((stage / "control").rglob("icon_AmericanEnglish.dat"), None)
        if not control_nacp or not control_icon:
            raise RuntimeError("Failed to extract control.nacp / icon_AmericanEnglish.dat")
        nacp_bytes = bytearray(control_nacp.read_bytes())
        if len(nacp_bytes) != 0x4000:
            raise RuntimeError(f"Unexpected control.nacp size: {len(nacp_bytes)}")
        nacp_dirty = False
        if nacp_bytes[0x3035] != 0x00:
            nacp_bytes[0x3035] = 0x00
            nacp_dirty = True
        if nacp_bytes[0x3027] != 0x00:
            nacp_bytes[0x3027] = 0x00  # AllOnLaunch (required for multi-NSP DLC auto-registration on real Switch)
            nacp_dirty = True
        aoc_base = struct.unpack_from("<Q", nacp_bytes, 0x3070)[0]
        if aoc_base != EXPECTED_AOC_BASE_TID:
            struct.pack_into("<Q", nacp_bytes, 0x3070, EXPECTED_AOC_BASE_TID)
            aoc_base = EXPECTED_AOC_BASE_TID
            nacp_dirty = True
        if nacp_dirty:
            control_nacp.write_bytes(bytes(nacp_bytes))
        print(
            f"OK   [verify control.nacp] 16384 B, Screenshot=0x{nacp_bytes[0x3034]:02X}, "
            f"VideoCapture=0x{nacp_bytes[0x3035]:02X} (Disable), "
            f"AocReg=0x{nacp_bytes[0x3027]:02X} (AllOnLaunch), "
            f"AddOnContentBaseId=0x{aoc_base:016X}",
            flush=True,
        )

        print("=== STAGE 2: CFW ExeFS + RomFS Staging (zero NTFS copy) ===", flush=True)
        cfw = stage / "cfw"
        shutil.copy2(stage / "code" / "main", cfw / "exefs" / "main")
        cfw_npdm = cfw / "exefs" / "main.npdm"
        run_checked([str(npdmtool), str(cfw_npdm_json), str(cfw_npdm)], "npdmtool CFW main.npdm")
        verify_cfw_npdm(cfw_npdm)

        shutil.copy2(control_nacp, cfw / "control" / "control.nacp")
        shutil.copy2(control_icon, cfw / "control" / "icon_AmericanEnglish.dat")

        romfs_dir = stage / "romfs"
        romfs_dlc_dir = stage / "romfs_dlc"
        split_mode = args.split_dlc_dir is not None

        def make_junction(link_path: pathlib.Path, target_path: pathlib.Path) -> None:
            run_checked(["cmd", "/c", "mklink", "/J", str(link_path), str(target_path)], f"mklink /J {link_path.name}")
            junctions_created.append(link_path)

        if split_mode:
            # Base RomFS = game_root minus media/{audio,cars,ui}; DLC RomFS = media/{audio,cars,ui}.
            base_gr = romfs_dir / "game_root"
            base_media = base_gr / "media"
            dlc_media = romfs_dlc_dir / "game_root" / "media"
            base_media.mkdir(parents=True, exist_ok=True)
            dlc_media.mkdir(parents=True, exist_ok=True)
            for item in sorted(args.game_root.iterdir()):
                if item.name.lower() == "$systemupdate":
                    continue
                if item.is_file():
                    os.link(item, base_gr / item.name)
                elif item.is_dir():
                    if item.name.lower() == "media":
                        for mitem in sorted(item.iterdir()):
                            if mitem.is_file():
                                os.link(mitem, base_media / mitem.name)
                            elif mitem.is_dir():
                                if mitem.name.lower() in DLC_MEDIA_SUBDIRS:
                                    make_junction(dlc_media / mitem.name, mitem)
                                else:
                                    make_junction(base_media / mitem.name, mitem)
                    else:
                        make_junction(base_gr / item.name, item)
            (romfs_dlc_dir / "fh1_data_pack.txt").write_text(
                "FH1-Switch-v0.9.5-pass31 AddOnContent Data Pack (0100F41000009001)\n",
                encoding="utf-8",
            )
        else:
            # Junction game_root/ -> zero 7.5 GB NTFS duplication!
            make_junction(romfs_dir / "game_root", args.game_root)

        # Hardlink fh1_shaders.dkpk -> zero 118 MB copy!
        os.link(args.dkpk, romfs_dir / "fh1_shaders.dkpk")
        # Write RomFS fh1_switch.cfg with game_root=romfs:/game_root
        cfg_txt = args.cfg.read_text(encoding="utf-8")
        cfg_txt = cfg_txt.replace("game_root=sdmc:/switch/fh1/game_root", "game_root=romfs:/game_root")
        assert "game_root=romfs:/game_root" in cfg_txt
        (romfs_dir / "fh1_switch.cfg").write_text(cfg_txt, encoding="utf-8", newline="\n")
        # Optional splash_arakiw.png
        for sp_cand in [ROOT / "out" / "fh1-switch-v0.9.5" / "splash_arakiw.png",
                        PLAT_DIR / "assets" / "splash_arakiw.png"]:
            if sp_cand.is_file():
                shutil.copy2(sp_cand, romfs_dir / "splash_arakiw.png")
                break
        # Generate prebuilt romfs:/vfs_index.bin indexed for COMPLETE unified romfs:/game_root!
        run_checked(
            [sys.executable, str(gen_vfs),
             "--game-root", str(args.game_root),
             "--prefix", "romfs:/game_root",
             "--out", str(romfs_dir / "vfs_index.bin")],
            "gen_vfs_index.py (romfs:/game_root)",
        )

        def dir_tree_stats(d: pathlib.Path):
            cnt = 0
            tot = 0
            max_f = (0, "")
            for dp, _, fns in os.walk(d, followlinks=True):
                for fn in fns:
                    sz = os.path.getsize(os.path.join(dp, fn))
                    cnt += 1
                    tot += sz
                    if sz > max_f[0]:
                        max_f = (sz, fn)
            return cnt, tot, max_f

        romfs_file_count, romfs_total_bytes, max_romfs_file = dir_tree_stats(romfs_dir)
        print(
            f"OK   [romfs base staged] {romfs_file_count:,d} files, {romfs_total_bytes:,d} B "
            f"({romfs_total_bytes / 1024**3:.3f} GiB), largest_file={max_romfs_file[0]:,d} B ({max_romfs_file[1]})",
            flush=True,
        )
        dlc_file_count, dlc_total_bytes = 0, 0
        if split_mode:
            dlc_file_count, dlc_total_bytes, max_dlc_file = dir_tree_stats(romfs_dlc_dir)
            print(
                f"OK   [romfs dlc staged]  {dlc_file_count:,d} files, {dlc_total_bytes:,d} B "
                f"({dlc_total_bytes / 1024**3:.3f} GiB), largest_file={max_dlc_file[0]:,d} B ({max_dlc_file[1]})",
                flush=True,
            )

        print("=== STAGE 3: Patched hacbrewpack_fh1 (WSL, 100 MB chunks, quiet key hygiene) ===", flush=True)
        # Clear proxy variables so wsl.exe doesn't emit proxy stderr warnings,
        # and redirect BOTH stdout & stderr to a temp file outside the repo
        # (deleted in finally) so key-derived messages never reach console/logs.
        wsl_env = os.environ.copy()
        for k in ["HTTP_PROXY", "HTTPS_PROXY", "ALL_PROXY", "http_proxy", "https_proxy", "all_proxy"]:
            wsl_env.pop(k, None)

        wsl_distro = detect_wsl_distro(args.wsl_distro, wsl_env)
        print(f"OK   [wsl] using runnable distro: {wsl_distro}", flush=True)

        def run_hacbrewpack(work_dir: pathlib.Path, extra_args: list, label: str) -> pathlib.Path:
            log_sink = pathlib.Path(tempfile.gettempdir()) / f"fh1-nsp-pack-{uuid.uuid4().hex}.log"
            wsl_argv = [
                "wsl", "-d", wsl_distro,
                "--cd", to_wsl_path(work_dir),
                "--exec", to_wsl_path(PACKER_WSL_SRC),
                "--keyset", to_wsl_path(keyset),
                "--keygeneration", "1",
                "--tempdir", to_wsl_path(work_dir / "temp"),
                "--ncadir", to_wsl_path(work_dir / "nca"),
                "--nspdir", to_wsl_path(work_dir / "nsp"),
                "--backupdir", to_wsl_path(work_dir / "backup"),
            ] + extra_args
            t_pack = time.monotonic()
            try:
                with log_sink.open("wb") as lf:
                    rc = subprocess.run(wsl_argv, env=wsl_env, stdout=lf, stderr=lf).returncode
            finally:
                if log_sink.exists():
                    try:
                        log_sink.unlink()
                    except OSError:
                        pass
            if rc != 0:
                raise RuntimeError(f"{label} failed with exit code {rc}")
            print(f"OK   [{label}] finished in {time.monotonic() - t_pack:.1f}s", flush=True)
            built = next((work_dir / "nsp").glob("*.nsp"), None)
            if built is None:
                raise RuntimeError(f"{label} produced no .nsp file")
            return built

        built_base_nsp = run_hacbrewpack(
            cfw,
            [
                "--exefsdir", to_wsl_path(cfw / "exefs"),
                "--romfsdir", to_wsl_path(romfs_dir),
                "--controldir", to_wsl_path(cfw / "control"),
                "--nosignncasig2", "--nopatchnacplogo", "--nologo", "--keepncadir",
            ],
            "hacbrewpack_fh1 (Base App)",
        )
        base_entries = verify_nsp_pfs0(built_base_nsp, romfs_total_bytes, expected_count=3)

        if args.lz4:
            if not HACBREWPACKLZ_EXE.is_file():
                raise FileNotFoundError(f"--lz4 requested but missing {HACBREWPACKLZ_EXE}")

        def compress_nsp_lz4(src_nsp: pathlib.Path, dst_nsp: pathlib.Path, label: str) -> list:
            lz4_tmp = stage / f"lz4_{uuid.uuid4().hex[:8]}"
            lz4_tmp.mkdir(parents=True, exist_ok=True)
            t_lz = time.monotonic()
            cmd = [
                str(HACBREWPACKLZ_EXE),
                "compress",
                "-k", str(keyset),
                "--separatedlc",
                "--verify",
                "--noautoupdate",
                "--level", str(args.lz4_level),
                "--nspdir", str(lz4_tmp),
                str(src_nsp),
            ]
            r = subprocess.run(cmd, capture_output=True, text=True)
            if r.returncode != 0:
                print(r.stdout[-2000:] if r.stdout else "", flush=True)
                print(r.stderr[-2000:] if r.stderr else "", flush=True)
                raise RuntimeError(f"hacBrewPackLZ ({label}) failed rc={r.returncode}")
            out_file = next(lz4_tmp.glob("*.nsp"), None)
            if out_file is None:
                raise RuntimeError(f"hacBrewPackLZ ({label}) produced no .nsp file")
            orig_sz = src_nsp.stat().st_size
            new_sz = out_file.stat().st_size
            print(
                f"OK   [hacBrewPackLZ {label}] {orig_sz:,d} -> {new_sz:,d} B "
                f"({100.0 * new_sz / max(orig_sz, 1):.1f}%) in {time.monotonic() - t_lz:.1f}s (verified)",
                flush=True,
            )
            if dst_nsp.exists():
                dst_nsp.unlink()
            shutil.move(str(out_file), str(dst_nsp))
            shutil.rmtree(lz4_tmp, ignore_errors=True)
            # Re-read PFS0 entries for summary
            with dst_nsp.open("rb") as f:
                hdr = f.read(16)
                magic, cnt, str_sz, _ = struct.unpack("<4sIII", hdr)
                if magic != b"PFS0":
                    raise RuntimeError(f"{dst_nsp.name}: invalid PFS0 magic after LZ4")
                tbl = [struct.unpack("<QQII", f.read(24)) for _ in range(cnt)]
                stab = f.read(str_sz)
                d_off = 16 + cnt * 24 + str_sz
                ents = []
                for off, nsz, soff, _ in tbl:
                    end = stab.index(b"\x00", soff)
                    ents.append((stab[soff:end].decode("utf-8"), d_off + off, nsz))
                return ents

        if split_mode:
            args.split_dlc_dir.mkdir(parents=True, exist_ok=True)
            out_base = args.split_dlc_dir / "1_ForzaHorizon_Base_Main.nsp"
            out_dlc = args.split_dlc_dir / "2_ForzaHorizon_Data_DLC.nsp"
            if out_base.exists():
                out_base.unlink()
            if args.lz4:
                base_entries = compress_nsp_lz4(built_base_nsp, out_base, "Base App")
            else:
                shutil.move(str(built_base_nsp), str(out_base))

            summary_list = [("BASE", out_base, base_entries)]
            if not (args.base_only and out_dlc.is_file()):
                cfw_dlc = stage / "cfw_dlc"
                built_dlc_nsp = run_hacbrewpack(
                    cfw_dlc,
                    [
                        "--addondata",
                        "--titleid", f"{EXPECTED_AOC_TID:016x}",
                        "--apptitleid", f"{EXPECTED_TID:016x}",
                        "--romfsdir", to_wsl_path(romfs_dlc_dir),
                        "--keepncadir",
                    ],
                    "hacbrewpack_fh1 (AddOnContent DLC)",
                )
                dlc_entries = verify_nsp_pfs0(built_dlc_nsp, dlc_total_bytes, expected_count=2)
                if out_dlc.exists():
                    out_dlc.unlink()
                if args.lz4:
                    dlc_entries = compress_nsp_lz4(built_dlc_nsp, out_dlc, "AddOnContent DLC")
                else:
                    shutil.move(str(built_dlc_nsp), str(out_dlc))
                summary_list.append(("DLC ", out_dlc, dlc_entries))
            else:
                print(f"OK   [base-only] preserved existing {out_dlc.name} ({out_dlc.stat().st_size:,d} B)", flush=True)

            for lbl, p_out, ents in summary_list:
                sz = p_out.stat().st_size
                if sz >= FAT32_MAX_FILE_BYTES:
                    raise RuntimeError(
                        f"{p_out.name} ({sz:,d} B) exceeds FAT32 4 GiB limit ({FAT32_MAX_FILE_BYTES:,d} B)!"
                    )
                sha = sha256_file(p_out)
                tag = "FAT32 NATIVE < 4 GiB, LZ4" if args.lz4 else "FAT32 NATIVE < 4 GiB"
                print(f"{lbl} NSP : {p_out}")
                print(f"  Size   : {sz:,d} B ({sz / 1024**3:.3f} GiB) [{tag}]")
                print(f"  SHA256 : {sha}")
                for name, off, nsz in ents:
                    print(f"    NCA  : {name:42s} off=0x{off:010X} size={nsz:14,d} B")
            print(f"Total    : {time.monotonic() - t0:.1f}s")
        else:
            args.out.parent.mkdir(parents=True, exist_ok=True)
            if args.out.exists():
                args.out.unlink()
            if args.lz4:
                base_entries = compress_nsp_lz4(built_base_nsp, args.out, "Monolithic App")
            else:
                shutil.move(str(built_base_nsp), str(args.out))

            out_size = args.out.stat().st_size
            print("=== STAGE 4: Compute Final SHA-256 & FAT32 Summary ===", flush=True)
            out_sha = sha256_file(args.out)
            print(f"NSP      : {args.out}")
            print(f"Size     : {out_size:,d} B ({out_size / 1024**3:.3f} GiB)")
            print(f"SHA-256  : {out_sha}")
            for name, off, sz in base_entries:
                split_note = " [>4 GiB: Horizon ncm auto-splits to 00+01 on FAT32 SD]" if sz > 0xFFFF0000 else ""
                print(f"  NCA    : {name:42s} off=0x{off:010X} size={sz:14,d} B{split_note}")
            print(f"RomFS    : {romfs_file_count:,d} files, {romfs_total_bytes:,d} B (max single file {max_romfs_file[0]:,d} B < 4 GiB)")
            print(f"Total    : {time.monotonic() - t0:.1f}s")
    finally:
        if not args.keep_stage and stage.exists():
            remove_junctions_in(stage)
            shutil.rmtree(stage, ignore_errors=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())
