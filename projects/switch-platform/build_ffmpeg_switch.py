#!/usr/bin/env python3
"""
build_ffmpeg_switch.py -- Build curated ARM64 NEON FFmpeg XMA1/XMA2/WMAPRO
static library (libffmpeg_xma_switch.a) + ShiftGlue xma_context/xma_decoder
for Nintendo Switch using native Windows devkitA64.
"""

from concurrent.futures import ThreadPoolExecutor, as_completed
import os
import pathlib
import shutil
import subprocess
import sys
import time

ROOT = pathlib.Path(r"E:\AI\FH1_SWITCH")
DKP = pathlib.Path(
    os.environ.get(
        "FH1_DEVKITPRO",
        r"E:\AI\RealRacing3-switch\.tools\devkitPro\msys64\opt\devkitpro",
    )
)
SDK = ROOT / ".local" / "pinyon-shift" / "thirdparty" / "shiftglue-sdk"
FFMPEG = SDK / "thirdparty" / "FFmpeg"
OVERLAY = SDK / "thirdparty" / "ffmpeg-overlay"
PLAT_DIR = ROOT / "projects" / "switch-platform"
OUT_DIR = PLAT_DIR / "out" / "ffmpeg"
OV_OUT = OUT_DIR / "overlay" / "libavcodec"

GCC = DKP / "devkitA64" / "bin" / "aarch64-none-elf-gcc.exe"
GXX = DKP / "devkitA64" / "bin" / "aarch64-none-elf-g++.exe"
AR = DKP / "devkitA64" / "bin" / "aarch64-none-elf-ar.exe"

AVUTIL_SRCS = [
    "libavutil/adler32.c",
    "libavutil/aes.c",
    "libavutil/aes_ctr.c",
    "libavutil/audio_fifo.c",
    "libavutil/avstring.c",
    "libavutil/avsscanf.c",
    "libavutil/base64.c",
    "libavutil/blowfish.c",
    "libavutil/bprint.c",
    "libavutil/buffer.c",
    "libavutil/cast5.c",
    "libavutil/camellia.c",
    "libavutil/channel_layout.c",
    "libavutil/color_utils.c",
    "libavutil/cpu.c",
    "libavutil/crc.c",
    "libavutil/des.c",
    "libavutil/dict.c",
    "libavutil/display.c",
    "libavutil/dovi_meta.c",
    "libavutil/downmix_info.c",
    "libavutil/encryption_info.c",
    "libavutil/error.c",
    "libavutil/eval.c",
    "libavutil/fifo.c",
    "libavutil/file.c",
    "libavutil/file_open.c",
    "libavutil/float_dsp.c",
    "libavutil/fixed_dsp.c",
    "libavutil/frame.c",
    "libavutil/hash.c",
    "libavutil/hdr_dynamic_metadata.c",
    "libavutil/hmac.c",
    "libavutil/hwcontext.c",
    "libavutil/imgutils.c",
    "libavutil/integer.c",
    "libavutil/intmath.c",
    "libavutil/lfg.c",
    "libavutil/lls.c",
    "libavutil/log.c",
    "libavutil/log2_tab.c",
    "libavutil/mathematics.c",
    "libavutil/mastering_display_metadata.c",
    "libavutil/md5.c",
    "libavutil/mem.c",
    "libavutil/murmur3.c",
    "libavutil/opt.c",
    "libavutil/parseutils.c",
    "libavutil/pixdesc.c",
    "libavutil/pixelutils.c",
    "libavutil/random_seed.c",
    "libavutil/rational.c",
    "libavutil/reverse.c",
    "libavutil/rc4.c",
    "libavutil/ripemd.c",
    "libavutil/samplefmt.c",
    "libavutil/sha.c",
    "libavutil/sha512.c",
    "libavutil/slicethread.c",
    "libavutil/spherical.c",
    "libavutil/stereo3d.c",
    "libavutil/threadmessage.c",
    "libavutil/time.c",
    "libavutil/timecode.c",
    "libavutil/tree.c",
    "libavutil/twofish.c",
    "libavutil/utils.c",
    "libavutil/xga_font_data.c",
    "libavutil/xtea.c",
    "libavutil/tea.c",
    "libavutil/tx.c",
    "libavutil/tx_float.c",
    "libavutil/tx_double.c",
    "libavutil/tx_int32.c",
    "libavutil/video_enc_params.c",
    "libavutil/film_grain_params.c",
    "libavutil/aarch64/cpu.c",
    "libavutil/aarch64/float_dsp_init.c",
    "libavutil/aarch64/float_dsp_neon.S",
]

AVCODEC_SRCS = [
    "libavcodec/ac3_parser.c",
    "libavcodec/adts_parser.c",
    "libavcodec/allcodecs.c",
    "libavcodec/avcodec.c",
    "libavcodec/avdct.c",
    "libavcodec/avpacket.c",
    "libavcodec/avpicture.c",
    "libavcodec/bitstream.c",
    "libavcodec/bitstream_filter.c",
    "libavcodec/bitstream_filters.c",
    "libavcodec/bsf.c",
    "libavcodec/codec_desc.c",
    "libavcodec/codec_par.c",
    "libavcodec/d3d11va.c",
    "libavcodec/decode.c",
    "libavcodec/dirac.c",
    "libavcodec/dv_profile.c",
    "libavcodec/encode.c",
    "libavcodec/imgconvert.c",
    "libavcodec/jni.c",
    "libavcodec/mathtables.c",
    "libavcodec/mediacodec.c",
    "libavcodec/mpeg12framerate.c",
    "libavcodec/options.c",
    "libavcodec/parser.c",
    "libavcodec/parsers.c",
    "libavcodec/profiles.c",
    "libavcodec/qsv_api.c",
    "libavcodec/raw.c",
    "libavcodec/utils.c",
    "libavcodec/vorbis_parser.c",
    "libavcodec/xiph.c",
    "libavcodec/faandct.c",
    "libavcodec/faanidct.c",
    "libavcodec/fdctdsp.c",
    "libavcodec/jfdctfst.c",
    "libavcodec/jfdctint.c",
    "libavcodec/idctdsp.c",
    "libavcodec/simple_idct.c",
    "libavcodec/jrevdct.c",
    "libavcodec/mdct_float.c",
    "libavcodec/mdct_fixed_32.c",
    "libavcodec/sinewin.c",
    "libavcodec/wma_freqs.c",
    "libavcodec/wmaprodec.c",
    "libavcodec/wmadec.c",
    "libavcodec/wma.c",
    "libavcodec/wma_common.c",
    "libavcodec/mpegaudio.c",
    "libavcodec/mpegaudiodata.c",
    "libavcodec/mpegaudiodecheader.c",
    "libavcodec/mpegaudiodec_common.c",
    "libavcodec/mpegaudiodec_float.c",
    "libavcodec/mpegaudiodec_fixed.c",
    "libavcodec/mpegaudiodsp.c",
    "libavcodec/mpegaudiodsp_data.c",
    "libavcodec/mpegaudiodsp_float.c",
    "libavcodec/mpegaudiodsp_fixed.c",
    "libavcodec/mpegaudio_parser.c",
    "libavcodec/dct.c",
    "libavcodec/dct32_float.c",
    "libavcodec/dct32_fixed.c",
    "libavcodec/rdft.c",
    "libavcodec/aactab.c",
    "libavcodec/null_bsf.c",
    "libavcodec/pthread.c",
    "libavcodec/pthread_slice.c",
    "libavcodec/pthread_frame.c",
    "libavcodec/avfft.c",
    "libavcodec/fft_float.c",
    "libavcodec/fft_fixed_32.c",
    "libavcodec/fft_init_table.c",
    "libavcodec/aarch64/fft_init_aarch64.c",
    "libavcodec/aarch64/fft_neon.S",
    "libavcodec/aarch64/mdct_neon.S",
    "libavcodec/aarch64/simple_idct_neon.S",
    "libavcodec/aarch64/videodsp.S",
    "libavcodec/aarch64/neon.S",
    "libavcodec/aarch64/mpegaudiodsp_init.c",
    "libavcodec/aarch64/mpegaudiodsp_neon.S",
]


def make_env() -> dict:
    env = os.environ.copy()
    env["DEVKITPRO"] = str(DKP).replace("\\", "/")
    msys_usr_bin = DKP.parent.parent / "usr" / "bin"
    env["PATH"] = ";".join([
        str(DKP / "devkitA64" / "bin"),
        str(DKP / "tools" / "bin"),
        str(msys_usr_bin),
        env.get("PATH", ""),
    ])
    return env


def run_one(cmd: list, env: dict, label: str) -> tuple:
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    return (label, r.returncode, r.stdout, r.stderr)


def main() -> None:
    t0 = time.monotonic()
    force = "--clean" in sys.argv
    env = make_env()

    OUT_DIR.mkdir(parents=True, exist_ok=True)
    OV_OUT.mkdir(parents=True, exist_ok=True)
    for fn in ["codec_list.c", "parser_list.c", "bsf_list.c"]:
        shutil.copy2(OVERLAY / fn, OV_OUT / fn)

    arch = ["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE"]
    c_flags = [
        "-std=gnu11", "-O2", "-w", "-fvisibility=hidden",
        "-ffunction-sections", "-fdata-sections",
        "-D__SWITCH__", "-DHAVE_AV_CONFIG_H", "-D_USE_MATH_DEFINES",
        "-DHAVE_NEON=1", "-DHAVE_ARMV8=1", "-DHAVE_INLINE_ASM=1",
        "-I", str(PLAT_DIR / "compat_ffmpeg"),
        "-I", str(OUT_DIR / "overlay"),
        "-I", str(FFMPEG),
        "-I", str(FFMPEG / "compat" / "atomics" / "gcc"),
        "-isystem", str(PLAT_DIR / "compat_include"),
        "-isystem", str(DKP / "libnx" / "include"),
    ] + arch

    asm_flags = [
        "-O2", "-w",
        "-D__SWITCH__", "-DHAVE_AV_CONFIG_H",
        "-DHAVE_NEON=1", "-DHAVE_ARMV8=1", "-DHAVE_INLINE_ASM=1",
        "-I", str(PLAT_DIR / "compat_ffmpeg"),
        "-I", str(FFMPEG),
    ] + arch

    jobs = []
    objs = []
    for rel in AVUTIL_SRCS + AVCODEC_SRCS:
        src = FFMPEG / rel
        obj = OUT_DIR / "objs" / (rel.replace("/", "_") + ".o")
        obj.parent.mkdir(parents=True, exist_ok=True)
        objs.append(obj)
        if not force and obj.exists() and obj.stat().st_mtime >= src.stat().st_mtime:
            continue
        flags = asm_flags if rel.endswith(".S") else c_flags
        jobs.append(([str(GCC)] + flags + ["-c", str(src), "-o", str(obj)], rel))

    # Also compile ShiftGlue xma_context.cpp & xma_decoder.cpp into the same archive!
    cxx_xma = [
        "-std=gnu++23", "-O2", "-fno-strict-aliasing", "-fno-char8_t", "-w",
        "-ffunction-sections", "-fdata-sections",
        "-D__SWITCH__", "-DREX_PHYSICAL_HEAP_4K_PAGES=1",
        "-DSPDLOG_NO_TZ_OFFSET", "-DSPDLOG_FMT_EXTERNAL=1", "-DFMT_HEADER_ONLY=1",
        '-DREXGLUE_BUILD_CONFIG="Release"', "-DNDEBUG",
        "-isystem", str(PLAT_DIR / "compat_include"),
        "-isystem", str(DKP / "libnx" / "include"),
        "-I", str(PLAT_DIR / "out" / "generated_include"),
        "-I", str(SDK / "include"),
        "-I", str(SDK / "src"),
        "-I", str(FFMPEG),
        "-isystem", str(SDK / "thirdparty" / "fmt" / "include"),
        "-isystem", str(SDK / "thirdparty" / "spdlog" / "include"),
        "-isystem", str(SDK / "thirdparty" / "simde"),
        "-isystem", str(SDK / "thirdparty" / "xxHash"),
    ] + arch

    sdk_abi_headers = [
        SDK / "include" / "rex" / "thread.h",
        SDK / "include" / "rex" / "system" / "xthread.h",
    ]
    sdk_abi_mtime = max(
        (h.stat().st_mtime for h in sdk_abi_headers if h.exists()),
        default=0.0,
    )
    for rel in ["src/audio/xma_context.cpp", "src/audio/xma_decoder.cpp"]:
        src = SDK / rel
        obj = OUT_DIR / "objs" / (rel.replace("/", "_") + ".o")
        objs.append(obj)
        need_mtime = max(src.stat().st_mtime, sdk_abi_mtime)
        if not force and obj.exists() and obj.stat().st_mtime >= need_mtime:
            continue
        jobs.append(([str(GXX)] + cxx_xma + ["-c", str(src), "-o", str(obj)], rel))

    failures = []
    if jobs:
        workers = max(1, min(os.cpu_count() or 4, len(jobs)))
        with ThreadPoolExecutor(max_workers=workers) as ex:
            futs = [ex.submit(run_one, cmd, env, lbl) for cmd, lbl in jobs]
            for fut in as_completed(futs):
                lbl, rc, out, err = fut.result()
                if rc != 0:
                    failures.append((lbl, rc, out, err))
        print(f"FFmpeg Switch compile: {len(jobs) - len(failures)}/{len(jobs)} OK, {len(failures)} failed")
        if failures:
            for lbl, rc, out, err in failures[:8]:
                print(f"\n--- FAIL [{lbl}] rc={rc} ---\n{err[:1800]}")
            sys.exit(1)
    else:
        print(f"FFmpeg Switch compile: all {len(objs)} objects up to date")

    lib = PLAT_DIR / "out" / "libffmpeg_xma_switch.a"
    r = subprocess.run([str(AR), "rcs", str(lib)] + [str(o) for o in objs], env=env, capture_output=True, text=True)
    if r.returncode != 0:
        print("FAIL ar:", r.stderr)
        sys.exit(r.returncode)
    print(f"OK   libffmpeg_xma_switch.a ({lib.stat().st_size:,d} B) in {time.monotonic() - t0:.1f}s")


if __name__ == "__main__":
    main()
