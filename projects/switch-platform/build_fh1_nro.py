#!/usr/bin/env python3
"""
build_fh1_nro.py -- Native-Windows parallel Cortex-A57 Switch builder for
Forza Horizon 1 (pinyon-shift v0.9.5 + ShiftGlue + native deko3d + FFmpeg XMA).

Builds:
  1. Precompiled headers (.gch) for default, speech, xmedia generated code.
  2. All 66 generated default.xex C++ translation units.
  3. All 10 generated SpeechFacade_default.xex C++ units -> localized speech_merged.o.
  4. All 13 generated XMediaFacade_default.xex C++ units -> localized xmedia_merged.o.
  5. Portable pinyon-shift v0.9.5 host hooks + all 15 ARM64 guest_native accelerators
     (linked as raw .o objects so strong definitions override generated weak functions!).
  6. fh1_switch_main.cpp + Switch archives -> out/fh1-switch-v0.9.5/fh1-switch.nro
"""

from concurrent.futures import ThreadPoolExecutor, as_completed
import os
import pathlib
import re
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
PS = ROOT / ".local" / "pinyon-shift"
SDK = PS / "thirdparty" / "shiftglue-sdk"
GEN = PS / ".local" / "generated"
PLAT_DIR = ROOT / "projects" / "switch-platform"
PLAT_OUT = PLAT_DIR / "out"
GEN_INC = PLAT_OUT / "generated_include"
OBJ_ROOT = ROOT / ".local" / "build-fh1-switch"
RELEASE_DIR = ROOT / "out" / "fh1-switch-v0.9.5"

GXX = DKP / "devkitA64" / "bin" / "aarch64-none-elf-g++.exe"
LD = DKP / "devkitA64" / "bin" / "aarch64-none-elf-ld.exe"
OBJCOPY = DKP / "devkitA64" / "bin" / "aarch64-none-elf-objcopy.exe"
ELF2NRO = DKP / "tools" / "bin" / "elf2nro.exe"
NACPTOOL = DKP / "tools" / "bin" / "nacptool.exe"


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


def run(cmd: list, env: dict, label: str) -> tuple:
    r = subprocess.run(cmd, env=env, capture_output=True, text=True)
    return (label, r.returncode, r.stdout, r.stderr)


def run_checked(cmd: list, env: dict, label: str) -> None:
    _, rc, out, err = run(cmd, env, label)
    if rc != 0:
        print(f"FAIL [{label}] rc={rc}")
        if out:
            print(out[:12000])
        if err:
            print(err[:12000])
        sys.exit(rc)
    print(f"OK   [{label}]")


def needs_rebuild(src: pathlib.Path, obj: pathlib.Path, force: bool = False, extra_deps: list = None) -> bool:
    if force or not obj.exists():
        return True
    obj_mt = obj.stat().st_mtime
    if src.stat().st_mtime > obj_mt:
        return True
    if extra_deps:
        for dep in extra_deps:
            if dep.exists() and dep.stat().st_mtime > obj_mt:
                return True
    return False


def compile_batch(jobs: list, env: dict, force: bool = False, workers: int = None, extra_deps: list = None) -> None:
    to_run = []
    skipped = 0
    for cmd, label, src, obj in jobs:
        obj.parent.mkdir(parents=True, exist_ok=True)
        if not needs_rebuild(src, obj, force, extra_deps=extra_deps):
            skipped += 1
            continue
        sz = src.stat().st_size if src.exists() else 0
        to_run.append((sz, cmd, label))
    if not to_run:
        print(f"OK   [batch] all {skipped} objects up to date")
        return

    # Schedule largest translation units first to minimize straggler tail time.
    to_run.sort(key=lambda item: item[0], reverse=True)
    w = workers or max(1, min(os.cpu_count() or 8, len(to_run)))
    t0 = time.monotonic()
    failures = []
    done = 0
    with ThreadPoolExecutor(max_workers=w) as ex:
        futs = {ex.submit(run, cmd, env, label): label for _, cmd, label in to_run}
        for fut in as_completed(futs):
            label, rc, out, err = fut.result()
            done += 1
            if rc != 0:
                failures.append((label, rc, out, err))
                print(f"FAIL [{label}] rc={rc}", flush=True)
            elif done % 10 == 0 or done == len(to_run):
                print(f"  [{done}/{len(to_run)}] compiled ({time.monotonic()-t0:.1f}s) last={label}", flush=True)

    print(f"OK   [batch] {done - len(failures)}/{len(to_run)} ok (reused {skipped}, failed {len(failures)}) in {time.monotonic()-t0:.1f}s")
    if failures:
        for label, rc, out, err in failures[:10]:
            print(f"\n--- FAIL [{label}] rc={rc} ---")
            if out:
                print(out[:2500])
            if err:
                print(err[:2500])
        sys.exit(1)


def common_includes() -> list:
    return [
        "-isystem", str(PLAT_DIR / "compat_include"),
        "-isystem", str(DKP / "libnx" / "include"),
        "-isystem", str(DKP / "portlibs" / "switch" / "include"),
        "-I", str(GEN_INC),
        "-I", str(PLAT_DIR / "src"),
        "-I", str(PS / "src"),
        "-I", str(PS / "include"),
        "-I", str(SDK / "include"),
        "-I", str(SDK / "src"),
        "-I", str(SDK),
        "-isystem", str(SDK / "thirdparty"),
        "-isystem", str(SDK / "thirdparty" / "fmt" / "include"),
        "-isystem", str(SDK / "thirdparty" / "spdlog" / "include"),
        "-isystem", str(SDK / "thirdparty" / "tomlplusplus" / "include"),
        "-isystem", str(SDK / "thirdparty" / "cli11" / "include"),
        "-isystem", str(SDK / "thirdparty" / "utfcpp" / "source"),
        "-isystem", str(SDK / "thirdparty" / "simde"),
        "-isystem", str(SDK / "thirdparty" / "xxHash"),
        "-isystem", str(SDK / "thirdparty" / "disruptorplus" / "include"),
        "-isystem", str(SDK / "thirdparty" / "o1heap" / "o1heap"),
        "-isystem", str(SDK / "thirdparty" / "imgui"),
        "-isystem", str(SDK / "thirdparty" / "stb"),
        "-isystem", str(SDK / "thirdparty" / "renderdoc"),
    ]


def main() -> None:
    t0 = time.monotonic()
    force = "--clean" in sys.argv
    env = make_env()
    OBJ_ROOT.mkdir(parents=True, exist_ok=True)
    RELEASE_DIR.mkdir(parents=True, exist_ok=True)

    arch = ["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE"]
    defs = [
        "-D__SWITCH__",
        "-DREX_PHYSICAL_HEAP_4K_PAGES=1",
        "-DREX_PLAIN_STACK=1",
        "-DSPDLOG_NO_TZ_OFFSET",
        "-DSPDLOG_FMT_EXTERNAL=1",
        "-DFMT_HEADER_ONLY=1",
        "-DREX_HAS_FIDELITYFX_SDK=1",
        '-DREXGLUE_BUILD_CONFIG="Release"',
        '-DPINYON_SHIFT_VERSION="0.9.5-switch"',
        "-Dstrtof_l(s,e,l)=strtof((s),(e))",
        "-DNDEBUG",
    ]
    cxx_base = [
        "-std=gnu++23", "-O3", "-fomit-frame-pointer", "-fno-strict-aliasing", "-fno-char8_t",
        "-ffunction-sections", "-fdata-sections",
    ] + defs + arch + common_includes()

    # Recompiled PPC C++ flags: -O3 -fomit-frame-pointer for peak Cortex-A57
    # runtime speed (Pass 31), -w for clean logs, -ffp-contract=off to preserve
    # exact Xenon FP semantics, and -mtp=soft for Horizon TLS safety.
    cxx_recomp = [
        "-std=gnu++23", "-O3", "-fomit-frame-pointer", "-fno-strict-aliasing", "-fno-char8_t",
        "-ffp-contract=off", "-ffunction-sections", "-fdata-sections", "-w",
    ] + defs + arch + common_includes()

    cxx_host = cxx_base + [
        "-Wall", "-Wno-unused-parameter", "-Wno-unused-variable",
        "-Wno-sign-compare", "-Wno-deprecated-declarations",
        "-Wno-unused-but-set-variable", "-Wno-reorder",
        "-Wno-pessimizing-move", "-Wno-missing-field-initializers",
    ]

    # 1. Build host & guest_native sources (portable subset from pinyon-shift/CMakeLists.txt)
    host_rel = [
        "src/pinyon_shift_runtime_hooks.cpp",
        "src/save_backups.cpp",
        "src/cvar_cycle.cpp",
        "src/cheats.cpp",
        "src/cheats_map.cpp",
        "src/audio_mix.cpp",
        "src/dev_options.cpp",
        "src/telemetry/forza_dash.cpp",
        "src/telemetry/telemetry_out.cpp",
        "src/telemetry/telemetry_probe.cpp",
        "src/dlc_token_unlocks.cpp",
        "src/dlc_treasure_map.cpp",
        "src/hud_toggle.cpp",
        "src/auto_start.cpp",
        "src/head_tracking/head_tracking.cpp",
        # All 15 ARM64 hand-written native accelerators (override weak PPC funcs!):
        "src/guest_native/guest_native.cpp",
        "src/guest_native/crt_math.cpp",
        "src/guest_native/lzx_decoder.cpp",
        "src/guest_native/title_waits.cpp",
        "src/guest_native/loading_screen.cpp",
        "src/guest_native/voice_chat.cpp",
        "src/guest_native/retire_code.cpp",
        "src/guest_native/fmod_stereo.cpp",
        "src/guest_native/fmod_dsp.cpp",
        "src/guest_native/car_physics.cpp",
        "src/guest_native/ui_update.cpp",
        "src/guest_native/fmod_reverb.cpp",
        "src/guest_native/fmod_output.cpp",
        # DLC, save, mods, UI helpers, native_renderer hooks:
        "src/dlc/rally_progress.cpp",
        "src/dlc/rally_pace_notes.cpp",
        "src/stall_dump.cpp",
        "src/save/car_cards.cpp",
        "src/save/live_profile.cpp",
        "src/save/profile_body.cpp",
        "src/mod/mod_host.cpp",
        "src/mod/overlay_device.cpp",
        "src/ui/fh1_ui_api.cpp",
        "src/ui/ui_strings.cpp",
        "src/ui/host_style.cpp",
        "src/ui/hostui/bitmap_font.cpp",
        "src/ui/hostui/fh1_archive.cpp",
        "src/ui/hostui/glyph_atlas.cpp",
        "src/ui/hostui/host_ui.cpp",
        "src/ui/hostui/menu.cpp",
        "src/ui/hostui/pad_glyphs.cpp",
        "src/ui/hostui/vector_font.cpp",
        "src/ui/hostui/xds_texture.cpp",
        "src/ui/music.cpp",
        "src/ui/photo_export.cpp",
        "src/ui/png_writer.cpp",
        "src/ui/xam_dialogs.cpp",
        "src/ui/achievements_menu.cpp",
        "src/ui/achievement_icons.cpp",
        "src/achievements/fh1_achievements.cpp",
        "src/achievements/achievement_progress.cpp",
        "src/achievements/achievement_strings.cpp",
        "src/ui/touch_pad.cpp",
        "src/config/host_config.cpp",
        "src/platform/display_hdr.cpp",
        "src/platform/graphics_probe.cpp",
        "src/platform/host_platform.cpp",
        "src/platform/sha256.cpp",
        "src/native_renderer/d3d_census.cpp",
        "src/native_renderer/d3d_draw.cpp",
        "src/native_renderer/d3d_program.cpp",
        "src/native_renderer/graphics_hooks.cpp",
        "src/native_renderer/guest_output_renderer.cpp",
        "src/native_renderer/shader_capture.cpp",
    ]

    host_jobs = []
    host_objs = []
    for rel in host_rel:
        src = PS / rel
        obj = OBJ_ROOT / "host" / (rel.replace("/", "_")[:-4] + ".o")
        extra = []
        if rel.endswith("head_tracking.cpp"):
            extra = ["-include", "arpa/inet.h"]
        elif rel.endswith("host_platform.cpp"):
            extra = ["-fchar8_t"]
        host_jobs.append(([str(GXX)] + cxx_host + extra + ["-c", str(src), "-o", str(obj)],
                          f"host/{src.name}", src, obj))
        host_objs.append(obj)

    stubs_src = PLAT_DIR / "src" / "fh1_switch_stubs.cpp"
    stubs_obj = OBJ_ROOT / "fh1_switch_stubs.o"
    host_jobs.append(([str(GXX)] + cxx_host + ["-c", str(stubs_src), "-o", str(stubs_obj)],
                      "fh1_switch_stubs.cpp", stubs_src, stubs_obj))
    host_objs.append(stubs_obj)

    # Switch-owned Pass 31/33 overrides: audio_update (15 Hz floor), scene_cull
    # (cockpit/night sun-shadow cascade kill + secondary-pass LOD bias), and
    # clean-room ARM64 native memcpy/FMOD accelerators (routed via --wrap).
    for sw_name in (
        "fh1_switch_audio_update.cpp",
        "fh1_switch_scene_cull.cpp",
        "fh1_switch_natives.cpp",
    ):
        sw_src = PLAT_DIR / "src" / sw_name
        sw_obj = OBJ_ROOT / (sw_name[:-4] + ".o")
        host_jobs.append(([str(GXX)] + cxx_host + ["-c", str(sw_src), "-o", str(sw_obj)],
                          sw_name, sw_src, sw_obj))
        host_objs.append(sw_obj)

    main_src = PLAT_DIR / "src" / "fh1_switch_main.cpp"
    main_obj = OBJ_ROOT / "fh1_switch_main.o"
    host_jobs.append(([str(GXX)] + cxx_host + ["-I", str(GEN / "default"), "-c", str(main_src), "-o", str(main_obj)],
                      "fh1_switch_main.cpp", main_src, main_obj))

    host_header_deps = [
        SDK / "include" / "rex" / "thread.h",
        SDK / "include" / "rex" / "system" / "xthread.h",
        SDK / "include" / "rex" / "graphics" / "command_processor.h",
        PLAT_DIR / "src" / "fh1_switch_natives_kernels.h",
    ]
    print("=== PHASE 1: Compile pinyon-shift v0.9.5 host hooks & ARM64 guest_native ===", flush=True)
    compile_batch(host_jobs, env, force=force, extra_deps=host_header_deps)

    # 2. Stage clean-room non-volatile generated modules under OBJ_ROOT/novol_gen
    #    (ZERO edits to .local/pinyon-shift/.local/generated/):
    #      a) Drop `volatile` ONLY from REX_LOAD_U8/16/32/64 and REX_STORE_U8/16/32/64
    #         in staged pinyon_shift_pch.h (MMIO & ref-store stay volatile).
    #      b) Insert zero-instruction compiler memory barriers (`asm volatile("" ::: "memory");`)
    #         at every backward-branch loop target `loc_XXXXXXXX:` per function so
    #         cross-thread/GPU spin-poll loops always reload from RAM.
    #      c) Compile pinyon_shift_register.cpp at -O1 without PCH (cuts 27 min -> ~15s!).
    NOVOL_STAGE_VER = "pass33-novol-v1"
    LBL_RE = re.compile(r"^(loc_[0-9A-Fa-f]+):$", re.M)
    GOTO_RE = re.compile(r"\bgoto (loc_[0-9A-Fa-f]+);")
    MACRO_VOL_RE = re.compile(
        r"^(#define REX_(?:LOAD|STORE)_U(?:8|16|32|64)\([^)]*\)\s+.*?\*\()volatile (u(?:8|16|32|64)\*\).*)$",
        re.M,
    )

    def transform_pch_novol(src_text: str) -> str:
        out, n = MACRO_VOL_RE.subn(r"\1\2", src_text)
        if n != 8:
            raise RuntimeError(f"Expected 8 REX_LOAD/STORE_U* macros in PCH, matched {n}")
        return out

    def transform_cpp_back_barriers(src_text: str) -> tuple:
        parts = src_text.split("DEFINE_REX_FUNC(")
        total_barriers = 0
        for idx in range(1, len(parts)):
            chunk = parts[idx]
            pos = {}
            for m in LBL_RE.finditer(chunk):
                pos[m.group(1)] = m.start()
            if not pos:
                continue
            back = set()
            for m in GOTO_RE.finditer(chunk):
                nm = m.group(1)
                lp = pos.get(nm)
                if lp is not None and lp < m.start():
                    back.add(nm)
            if not back:
                continue
            total_barriers += len(back)
            parts[idx] = LBL_RE.sub(
                lambda m: (f'{m.group(1)}:\n\tasm volatile("" ::: "memory");'
                           if m.group(1) in back else m.group(0)),
                chunk,
            )
        return "DEFINE_REX_FUNC(".join(parts), total_barriers

    def stage_novol_module(mod_name: str) -> pathlib.Path:
        src_dir = GEN / mod_name
        dst_dir = OBJ_ROOT / "novol_gen" / mod_name
        dst_dir.mkdir(parents=True, exist_ok=True)
        stamp_file = dst_dir / ".stage_ver"
        ver_changed = (not stamp_file.exists()) or (stamp_file.read_text(encoding="utf-8").strip() != NOVOL_STAGE_VER)
        staged_cnt = 0
        total_barriers = 0
        t_st = time.monotonic()

        for src in sorted(src_dir.iterdir()):
            if not src.is_file():
                continue
            dst = dst_dir / src.name
            if not ver_changed and not force and dst.exists() and dst.stat().st_mtime >= src.stat().st_mtime:
                continue
            if src.name == "pinyon_shift_pch.h":
                txt = transform_pch_novol(src.read_text(encoding="utf-8"))
                dst.write_text(txt, encoding="utf-8")
            elif src.suffix == ".cpp" and "recomp" in src.name:
                txt, n_bar = transform_cpp_back_barriers(src.read_text(encoding="utf-8"))
                total_barriers += n_bar
                dst.write_text(txt, encoding="utf-8")
            else:
                shutil.copy2(src, dst)
            staged_cnt += 1

        if ver_changed:
            stamp_file.write_text(NOVOL_STAGE_VER + "\n", encoding="utf-8")
        if staged_cnt > 0:
            print(f"OK   [stage {mod_name}] {staged_cnt} files staged (non-volatile + {total_barriers} loop barriers) in {time.monotonic()-t_st:.1f}s", flush=True)
        return dst_dir

    cxx_register_o1 = [
        "-std=gnu++23", "-O1", "-fomit-frame-pointer", "-fno-strict-aliasing", "-fno-char8_t",
        "-ffunction-sections", "-fdata-sections", "-w",
    ] + defs + arch + common_includes()

    def build_generated_module(mod_name: str, extra_reg_defs: list = None):
        mod_gen = stage_novol_module(mod_name)
        mod_obj_dir = OBJ_ROOT / f"gen_{mod_name}"
        mod_obj_dir.mkdir(parents=True, exist_ok=True)

        # Precompile staged non-volatile pinyon_shift_pch.h -> .gch
        pch_src = mod_gen / "pinyon_shift_pch.h"
        pch_out = mod_obj_dir / "pinyon_shift_pch.h.gch"
        rex_func_fix = PLAT_DIR / "compat_include" / "switch_rex_func.h"
        pch_rebuilt = False
        if needs_rebuild(pch_src, pch_out, force) or needs_rebuild(rex_func_fix, pch_out, False):
            run_checked(
                [str(GXX)] + cxx_recomp + ["-I", str(mod_gen),
                                           "-include", str(rex_func_fix),
                                           "-x", "c++-header",
                                           str(pch_src), "-o", str(pch_out)],
                env, f"pch {mod_name}",
            )
            pch_rebuilt = True

        cpps = sorted(mod_gen.glob("*.cpp"))
        jobs = []
        objs = []
        for src in cpps:
            obj = mod_obj_dir / (src.stem + ".o")
            extra = []
            if extra_reg_defs and src.name == "pinyon_shift_register.cpp":
                extra = extra_reg_defs
            if src.name == "pinyon_shift_register.cpp":
                # Flat 153k-line registrar table: compile at -O1 without PCH (~15s vs 27 min!).
                cmd = [str(GXX)] + cxx_register_o1 + [
                    "-I", str(mod_gen),
                ] + extra + ["-c", str(src), "-o", str(obj)]
            else:
                cmd = [str(GXX)] + cxx_recomp + [
                    "-I", str(mod_obj_dir), "-I", str(mod_gen),
                    "-include", str(mod_obj_dir / "pinyon_shift_pch.h"),
                ] + extra + ["-c", str(src), "-o", str(obj)]
            jobs.append((cmd, f"{mod_name}/{src.name}", src, obj))
            objs.append(obj)

        # Cap workers to 12 for giant generated recomp.*.cpp files (~5 MB C++ each)
        # so RAM stays well within budget while saturating CPU!
        print(f"=== PHASE 2 ({mod_name}): Compile {len(cpps)} generated C++ units (non-volatile) ===", flush=True)
        compile_batch(jobs, env, force=(force or pch_rebuilt), workers=min(12, os.cpu_count() or 8))
        return objs

    default_objs = build_generated_module("default")
    speech_objs = build_generated_module(
        "speech",
        ["-DReXModule_Register=ReXModule_Register_speech",
         "-DReXModule_GetImageInfo=ReXModule_GetImageInfo_speech"],
    )
    xmedia_objs = build_generated_module(
        "xmedia",
        ["-DReXModule_Register=ReXModule_Register_xmedia",
         "-DReXModule_GetImageInfo=ReXModule_GetImageInfo_xmedia"],
    )

    # 3. Merge & localize SpeechFacade and XMediaFacade into collision-free .o files!
    # Only localize non-C++-COMDAT symbols (keeping ReXModule_* and all _Z* COMDAT
    # template instances global so ld deduplicates C++ COMDAT groups cleanly!).
    print("=== PHASE 3: Localize SpeechFacade & XMediaFacade relocatable objects ===", flush=True)
    NM = DKP / "devkitA64" / "bin" / "aarch64-none-elf-nm.exe"

    def merge_and_localize(mod_name: str, objs: list, out_obj: pathlib.Path) -> None:
        keep_syms = {
            f"ReXModule_Register_{mod_name}",
            f"ReXModule_GetImageInfo_{mod_name}",
        }
        run_checked([str(LD), "-r", "-o", str(out_obj)] + [str(o) for o in objs],
                    env, f"ld -r {out_obj.name}")
        _, rc, nm_out, nm_err = run([str(NM), "--defined-only", "-g", "-j", str(out_obj)],
                                    env, f"nm {out_obj.name}")
        if rc != 0:
            print(f"FAIL [nm {out_obj.name}] {nm_err[:2000]}")
            sys.exit(rc)
        to_localize = []
        for line in nm_out.splitlines():
            sym = line.strip()
            if not sym or sym in keep_syms:
                continue
            # Leave C++ mangled COMDAT/template & DWARF COMDAT ref symbols global!
            if sym.startswith(("_Z", "_GLOBAL__", "DW.ref.")):
                continue
            to_localize.append(sym)
        loc_list = OBJ_ROOT / f"{mod_name}_localize_syms.txt"
        loc_list.write_text("\n".join(to_localize) + "\n", encoding="utf-8")
        run_checked([str(OBJCOPY), f"--localize-symbols={loc_list}", str(out_obj)],
                    env, f"objcopy localize {out_obj.name} ({len(to_localize)} syms)")

    speech_merged = OBJ_ROOT / "speech_facade_merged.o"
    xmedia_merged = OBJ_ROOT / "xmedia_facade_merged.o"
    merge_and_localize("speech", speech_objs, speech_merged)
    merge_and_localize("xmedia", xmedia_objs, xmedia_merged)

    # 4. Link final fh1-switch.elf & build fh1-switch.nro + fh1-switch.nacp!
    print("=== PHASE 4: Link fh1-switch.elf -> fh1-switch.nro ===", flush=True)
    elf_path = OBJ_ROOT / "fh1-switch.elf"
    nacp_path = RELEASE_DIR / "fh1-switch.nacp"
    nro_path = RELEASE_DIR / "fh1-switch.nro"

    # Write response file for long object list on Windows.
    rsp_path = OBJ_ROOT / "link_objs.rsp"
    all_objs = [main_obj] + host_objs + default_objs + [speech_merged, xmedia_merged]
    rsp_path.write_text("\n".join(str(p).replace("\\", "/") for p in all_objs) + "\n", encoding="utf-8")

    link_flags = [
        f"-specs={DKP}\\libnx\\switch.specs",
        "-Wl,-z,nopack-relative-relocs",
        "-Wl,--gc-sections",
        "-Wl,-u,fh1_neon_exception_trampoline_anchor",
        "-Wl,--wrap=nvGpuChannelGetErrorNotification",
        "-Wl,--wrap=dkCmdBufBindStorageBuffers",
        "-Wl,--wrap=dkCmdBufBindBlendStates",
        "-Wl,--wrap=abort",
        "-Wl,--wrap=__assert_func",
        "-Wl,--wrap=__imp__sub_82A7B3C4",
        "-Wl,--wrap=__imp__sub_82A7B0A0",
        "-Wl,--wrap=__imp__sub_82A7DBB8",
        "-Wl,--wrap=__imp__sub_83000278",
        "-Wl,--wrap=__imp__sub_83000350",
        "-Wl,--wrap=__imp__sub_82FAC780",
        "-L", str(DKP / "libnx" / "lib"),
        "-L", str(DKP / "portlibs" / "switch" / "lib"),
    ] + arch

    archives = [
        PLAT_OUT / "libfh1_switch_platform.a",
        PLAT_OUT / "libfh1_deko3d_xenos.a",
        PLAT_OUT / "librexgraphics_switch.a",
        PLAT_OUT / "librexruntime_switch.a",
        PLAT_OUT / "libffmpeg_xma_switch.a",
        PLAT_OUT / "librexfilesystem_switch.a",
        PLAT_OUT / "librexcore_switch.a",
    ]
    for a in archives:
        if not a.exists():
            print(f"MISSING archive: {a}")
            sys.exit(2)

    run_checked(
        [str(GXX)] + link_flags + [
            "-o", str(elf_path),
            f"@{rsp_path}",
            "-Wl,--start-group",
        ] + [str(a) for a in archives] + [
            "-Wl,--end-group",
            "-ldeko3d", "-lnx",
        ],
        env, "link fh1-switch.elf",
    )

    run_checked(
        [str(NACPTOOL), "--create", "Forza Horizon 1", "FH1-Switch", "0.9.5", str(nacp_path)],
        env, "nacptool fh1-switch.nacp",
    )
    icon_path = PLAT_DIR / "assets" / "fh1_icon_256.jpg"
    elf2nro_cmd = [str(ELF2NRO), str(elf_path), str(nro_path), f"--nacp={nacp_path}"]
    if icon_path.exists():
        elf2nro_cmd.append(f"--icon={icon_path}")
    run_checked(elf2nro_cmd, env, "elf2nro fh1-switch.nro")

    dt = time.monotonic() - t0
    print(f"\n=== FULL FH1-SWITCH BUILD COMPLETE ({dt:.1f}s) ===")
    print(f"  ELF:  {elf_path.stat().st_size:12,d} B  {elf_path}")
    print(f"  NRO:  {nro_path.stat().st_size:12,d} B  {nro_path}")
    print(f"  NACP: {nacp_path.stat().st_size:12,d} B  {nacp_path}")


if __name__ == "__main__":
    main()
