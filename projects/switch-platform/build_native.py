#!/usr/bin/env python3
"""
build_native.py -- Fast parallel native-Windows Switch build driver (zero Docker).

Uses local devkitPro (devkitA64 + libnx + deko3d + uam + elf2nro) to build:
  1. Generated Switch rex/version.h from shiftglue-sdk/include/rex/version.h.in.
  2. libfh1_switch_platform.a  -- Switch OS backend (SVC 0x74 guest memory,
     NEON-safe ExceptionHandler, signal-free Horizon threading, ARM64 CNTVCT clock,
     SDMC filesystem, MappedMemory, dynlib, libnx audout 187.5 Hz audio, libnx HID input).
  3. librexcore_switch.a       -- ShiftGlue SDK src/core/* + Xenos texture/format layer
     + ARM64 fiber switcher + xxHash.
  4. librexfilesystem_switch.a -- ShiftGlue SDK src/filesystem/* (VFS, HostPath, Disc, STFS).
  5. librexruntime_switch.a    -- ShiftGlue SDK src/system/* + src/kernel/* + src/input/*
     (non-SDL) + src/audio/* (core) + aes_128 + libmspack + o1heap + imgui.
  6. libdeko3d_backend.a + m3-deko3d-backend-skeleton.nro + .dksh shaders.
  7. switch-platform-selftest.nro -- Full Switch integration test linking all archives.
"""

from concurrent.futures import ThreadPoolExecutor, as_completed
import os
import pathlib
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
PLAT_DIR = ROOT / "projects" / "switch-platform"
DEKO_DIR = ROOT / "projects" / "m3-deko3d-backend-skeleton"
PROBE_ASM = ROOT / "eden-test" / "guestva-probe" / "exception_entry_neon.s"
GEN_INC = PLAT_DIR / "out" / "generated_include"

GCC = DKP / "devkitA64" / "bin" / "aarch64-none-elf-gcc.exe"
GXX = DKP / "devkitA64" / "bin" / "aarch64-none-elf-g++.exe"
AR = DKP / "devkitA64" / "bin" / "aarch64-none-elf-ar.exe"
UAM = DKP / "tools" / "bin" / "uam.exe"
ELF2NRO = DKP / "tools" / "bin" / "elf2nro.exe"


def make_env() -> dict:
    env = os.environ.copy()
    env["DEVKITPRO"] = str(DKP).replace("\\", "/")
    msys_usr_bin = DKP.parent.parent / "usr" / "bin"
    env["PATH"] = ";".join(
        [
            str(DKP / "devkitA64" / "bin"),
            str(DKP / "tools" / "bin"),
            str(msys_usr_bin),
            env.get("PATH", ""),
        ]
    )
    return env


def run(cmd: list, env: dict, label: str, cwd: pathlib.Path = None) -> tuple:
    r = subprocess.run(cmd, env=env, cwd=str(cwd) if cwd else None, capture_output=True, text=True)
    return (label, r.returncode, r.stdout, r.stderr)


def run_checked(cmd: list, env: dict, label: str, cwd: pathlib.Path = None) -> None:
    _, rc, out, err = run(cmd, env, label, cwd)
    if rc != 0:
        print(f"FAIL [{label}] rc={rc}")
        if out:
            print(out[:4000])
        if err:
            print(err[:4000])
        sys.exit(rc)
    if err.strip():
        print(f"WARN [{label}]:\n{err.strip()[:1200]}")
    print(f"OK   [{label}]")


_DIR_HEADER_MTIME: dict[pathlib.Path, float] = {}


def _newest_header_mtime(folder: pathlib.Path) -> float:
    mt = _DIR_HEADER_MTIME.get(folder)
    if mt is None:
        mt = max((h.stat().st_mtime for h in folder.glob("*.h")), default=0.0)
        _DIR_HEADER_MTIME[folder] = mt
    return mt


def needs_rebuild(src: pathlib.Path, obj: pathlib.Path, force: bool = False) -> bool:
    if force or not obj.exists():
        return True
    obj_mt = obj.stat().st_mtime
    if src.stat().st_mtime > obj_mt:
        return True
    # Recompile sibling translation units whenever a local header changes to
    # prevent silent struct-layout ABI drift across incremental builds.
    return _newest_header_mtime(src.parent) > obj_mt


def compile_batch(jobs: list, env: dict, force: bool = False) -> None:
    """Compile (cmd, label, src, obj) jobs in parallel with incremental skip."""
    to_run = []
    skipped = 0
    for cmd, label, src, obj in jobs:
        obj.parent.mkdir(parents=True, exist_ok=True)
        if not needs_rebuild(src, obj, force):
            skipped += 1
            continue
        to_run.append((cmd, label))

    if not to_run:
        print(f"OK   [batch] all {skipped} objects up to date")
        return

    workers = max(1, min(os.cpu_count() or 4, len(to_run)))
    failures = []
    ok_count = 0
    with ThreadPoolExecutor(max_workers=workers) as ex:
        futs = {ex.submit(run, cmd, env, label): label for cmd, label in to_run}
        for fut in as_completed(futs):
            label, rc, out, err = fut.result()
            if rc != 0:
                failures.append((label, rc, out, err))
            else:
                ok_count += 1
                if err.strip() and label.startswith(("plat/", "deko3d/", "selftest")):
                    print(f"WARN [{label}]:\n{err.strip()[:800]}")

    print(f"OK   [batch] compiled {ok_count}/{len(to_run)} (reused {skipped}, failed {len(failures)})")
    if failures:
        print(f"\n=== {len(failures)} COMPILATION FAILURES ===")
        for label, rc, out, err in failures[:12]:
            print(f"\n--- FAIL [{label}] rc={rc} ---")
            if out:
                print(out[:2000])
            if err:
                print(err[:2000])
        sys.exit(1)


def ensure_sdk_patch(env: dict) -> None:
    plat_h = SDK / "include" / "rex" / "platform.h"
    if not plat_h.exists():
        print(f"ERROR: shiftglue-sdk not found at {SDK}")
        sys.exit(2)
    if "REX_PLATFORM_SWITCH" in plat_h.read_text(encoding="utf-8"):
        print("OK   [patch] 0001-shiftglue-switch-platform.patch already applied")
        return
    patch = PLAT_DIR / "patches" / "0001-shiftglue-switch-platform.patch"
    run_checked(["git", "-C", str(SDK), "apply", str(patch)], env, "git apply 0001-shiftglue-switch-platform.patch")


def ensure_version_header() -> None:
    tmpl = (SDK / "include" / "rex" / "version.h.in").read_text(encoding="utf-8")
    repl = {
        "@REXGLUE_DERIVED_MAJOR@": "0",
        "@REXGLUE_DERIVED_MINOR@": "10",
        "@REXGLUE_DERIVED_PATCH@": "0",
        "@REXGLUE_DERIVED_TWEAK@": "0",
        "@REXGLUE_FULL_VERSION@": "0.10.0-switch",
        "@REXGLUE_NUMERIC_VERSION@": "0.10.0",
        "@REXGLUE_FLOOR_VERSION@": "0.10.0",
        "@REXGLUE_VERSION_CHANNEL@": "dev",
        "@REX_PLATFORM@": "switch-arm64",
        "@REXGLUE_BUILD_TIMESTAMP@": "20261207",
    }
    for k, v in repl.items():
        tmpl = tmpl.replace(k, v)
    out = GEN_INC / "rex" / "version.h"
    out.parent.mkdir(parents=True, exist_ok=True)
    if not out.exists() or out.read_text(encoding="utf-8") != tmpl:
        out.write_text(tmpl, encoding="utf-8")


def common_includes() -> list:
    return [
        "-isystem", str(PLAT_DIR / "compat_include"),
        "-isystem", str(DKP / "libnx" / "include"),
        "-isystem", str(DKP / "portlibs" / "switch" / "include"),
        "-I", str(GEN_INC),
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
        "-isystem", str(SDK / "thirdparty" / "libmspack" / "libmspack" / "mspack"),
        "-isystem", str(SDK / "thirdparty" / "imgui"),
        "-isystem", str(SDK / "thirdparty" / "stb"),
    ]


def main() -> None:
    t0 = time.monotonic()
    force = "--clean" in sys.argv
    env = make_env()
    for tool in [GCC, GXX, AR, UAM, ELF2NRO]:
        if not tool.exists():
            print(f"MISSING tool: {tool}")
            sys.exit(2)

    ensure_sdk_patch(env)
    ensure_version_header()

    arch = ["-march=armv8-a+crc+crypto", "-mtune=cortex-a57", "-mtp=soft", "-fPIE"]
    defs = [
        "-D__SWITCH__",
        "-DREX_PHYSICAL_HEAP_4K_PAGES=1",
        "-DSPDLOG_NO_TZ_OFFSET",
        "-DSPDLOG_FMT_EXTERNAL=1",
        "-DFMT_HEADER_ONLY=1",
        "-DREX_HAS_FIDELITYFX_SDK=1",
        '-DREXGLUE_BUILD_CONFIG="Release"',
        "-DNDEBUG",
    ]
    cxx_base = [
        "-std=gnu++23", "-O3", "-fomit-frame-pointer", "-fno-strict-aliasing", "-fno-char8_t",
        "-ffunction-sections", "-fdata-sections",
    ] + defs + arch + common_includes()
    cxx_strict = cxx_base + ["-Wall", "-Wextra", "-Wno-unused-parameter"]
    cxx_sdk = cxx_base + [
        "-Wall", "-Wno-unused-parameter", "-Wno-unused-variable",
        "-Wno-sign-compare", "-Wno-deprecated-declarations",
        "-Wno-unused-but-set-variable", "-Wno-reorder",
        "-Wno-pessimizing-move", "-Wno-frame-address",
    ]
    cxx_3p = cxx_base + ["-w"]
    c_3p = ["-std=gnu11", "-O3", "-fomit-frame-pointer", "-w", "-ffunction-sections", "-fdata-sections"] + defs + arch + common_includes()

    plat_out = PLAT_DIR / "out"
    plat_out.mkdir(exist_ok=True)
    plat_src = PLAT_DIR / "src"

    def add_jobs(rel_list, out_sub, compiler, flags, tag, extra_flags=None):
        jobs, objs = [], []
        ef = extra_flags or []
        for rel in rel_list:
            src = SDK / rel if isinstance(rel, str) else rel
            name = rel.replace("/", "_") if isinstance(rel, str) else rel.name
            obj = plat_out / out_sub / (pathlib.Path(name).stem + ".o")
            jobs.append(([str(compiler)] + flags + ef + ["-c", str(src), "-o", str(obj)],
                         f"{tag}/{src.name}", src, obj))
            objs.append(obj)
        return jobs, objs

    # 1. Switch platform library
    plat_cpps = [
        plat_src / f for f in [
            "guest_memory_switch.cpp",
            "memory_switch.cpp",
            "exception_handler_switch.cpp",
            "mapped_memory_switch.cpp",
            "dynlib_switch.cpp",
            "clock_switch.cpp",
            "filesystem_switch.cpp",
            "platform_misc_switch.cpp",
            "threading_switch.cpp",
            "switch_audio_system.cpp",
            "switch_input_driver.cpp",
            "switch_xam_ui.cpp",
            "fh1_boot_splash.cpp",
        ]
    ]
    plat_jobs, plat_objs = add_jobs(plat_cpps, "plat", GXX, cxx_strict, "plat", ["-I", str(plat_src)])
    asm_obj = plat_out / "plat" / "exception_entry_neon.o"
    plat_jobs.append(([str(GCC)] + arch + ["-D__SWITCH__", "-c", str(PROBE_ASM), "-o", str(asm_obj)],
                      "plat/exception_entry_neon.s", PROBE_ASM, asm_obj))
    plat_objs.append(asm_obj)

    # 2. librexcore_switch.a
    core_cpps = [
        "src/core/arena.cpp",
        "src/core/bit_map.cpp",
        "src/core/bit_stream.cpp",
        "src/core/byte_stream.cpp",
        "src/core/clock.cpp",
        "src/core/cvar.cpp",
        "src/core/exception_handler.cpp",
        "src/core/fiber_posix.cpp",
        "src/core/filesystem.cpp",
        "src/core/filesystem_wildcard.cpp",
        "src/core/hash.cpp",
        "src/core/huge_page_code.cpp",
        "src/core/logging.cpp",
        "src/core/memory.cpp",
        "src/core/mutex.cpp",
        "src/core/ring_buffer.cpp",
        "src/core/string_buffer.cpp",
        "src/core/sync_census.cpp",
        "src/core/threading.cpp",
        "src/core/timer_queue.cpp",
        "src/core/utf8.cpp",
        "src/core/vec128.cpp",
        "src/core/perf/counter.cpp",
        "src/graphics/xenos.cpp",
        "src/graphics/pipeline/texture/info.cpp",
        "src/graphics/pipeline/texture/info_formats.cpp",
        "src/graphics/pipeline/texture/extent.cpp",
        "src/graphics/pipeline/texture/util.cpp",
        "src/graphics/pipeline/texture/conversion.cpp",
    ]
    core_jobs, core_objs = add_jobs(core_cpps, "rexcore", GXX, cxx_sdk, "core")
    c_jobs_core, c_objs_core = add_jobs(["thirdparty/xxHash/xxhash.c"], "rexcore", GCC, c_3p, "core")
    core_jobs += c_jobs_core
    core_objs += c_objs_core

    # 3. librexfilesystem_switch.a
    fs_cpps = [
        "src/filesystem/device.cpp",
        "src/filesystem/entry.cpp",
        "src/filesystem/virtual_file_system.cpp",
        "src/filesystem/devices/disc_image_device.cpp",
        "src/filesystem/devices/disc_image_entry.cpp",
        "src/filesystem/devices/disc_image_file.cpp",
        "src/filesystem/devices/host_path_device.cpp",
        "src/filesystem/devices/host_path_entry.cpp",
        "src/filesystem/devices/host_path_file.cpp",
        "src/filesystem/devices/null_device.cpp",
        "src/filesystem/devices/null_entry.cpp",
        "src/filesystem/devices/null_file.cpp",
        "src/filesystem/devices/stfs_container_device.cpp",
        "src/filesystem/devices/stfs_container_entry.cpp",
        "src/filesystem/devices/stfs_container_file.cpp",
    ]
    fs_jobs, fs_objs = add_jobs(fs_cpps, "rexfs", GXX, cxx_sdk, "fs",
                                ["-I", str(SDK / "src" / "filesystem" / "devices")])

    # 4. librexruntime_switch.a (system + kernel + input non-SDL + audio core + 3p C/imgui)
    sys_cpps = [
        "src/system/runtime.cpp",
        "src/system/embedded_metadata.cpp",
        "src/system/achievement_manager.cpp",
        "src/system/achievements.cpp",
        "src/system/kernel_state.cpp",
        "src/system/xmemory.cpp",
        "src/system/kernel_module.cpp",
        "src/system/user_module.cpp",
        "src/system/xthread.cpp",
        "src/system/xevent.cpp",
        "src/system/gpu_write_signal.cpp",
        "src/system/d3d_census.cpp",
        "src/system/d3d_draw.cpp",
        "src/system/d3d_program.cpp",
        "src/system/xfile.cpp",
        "src/system/xmutant.cpp",
        "src/system/xsemaphore.cpp",
        "src/system/xtimer.cpp",
        "src/system/xiocompletion.cpp",
        "src/system/xnotifylistener.cpp",
        "src/system/xenumerator.cpp",
        "src/system/xsocket.cpp",
        "src/system/xsymboliclink.cpp",
        "src/system/xobject.cpp",
        "src/system/xmodule.cpp",
        "src/system/guest_path.cpp",
        "src/system/util/object_table.cpp",
        "src/system/util/native_list.cpp",
        "src/system/util/xdbf_utils.cpp",
        "src/system/util/gameinfo_utils.cpp",
        "src/system/xam/app_manager.cpp",
        "src/system/xam/content_manager.cpp",
        "src/system/xam/user_profile.cpp",
        "src/system/ppc_types.cpp",
        "src/system/elf_module.cpp",
        "src/system/entry_table.cpp",
        "src/system/export_resolver.cpp",
        "src/system/lzx.cpp",
        "src/system/mmio_handler.cpp",
        "src/system/map_parser.cpp",
        "src/system/module.cpp",
        "src/system/function_dispatcher.cpp",
        "src/system/fh1_occlusion_grid.cpp",
        "src/system/gpu_plugin_loader.cpp",
        "src/system/thread.cpp",
        "src/system/thread_state.cpp",
        "src/system/xex_module.cpp",
        # Kernel
        "src/kernel/kernel_init.cpp",
        "src/kernel/xam/xam_module.cpp",
        "src/kernel/xam/xam_avatar.cpp",
        "src/kernel/xam/xam_content.cpp",
        "src/kernel/xam/xam_content_aggregate.cpp",
        "src/kernel/xam/xam_content_device.cpp",
        "src/kernel/xam/xam_debug.cpp",
        "src/kernel/xam/xam_enum.cpp",
        "src/kernel/xam/xam_info.cpp",
        "src/kernel/xam/xam_input.cpp",
        "src/kernel/xam/xam_locale.cpp",
        "src/kernel/xam/xam_msg.cpp",
        "src/kernel/xam/xam_net.cpp",
        "src/kernel/xam/xam_notify.cpp",
        "src/kernel/xam/xam_nui.cpp",
        "src/kernel/xam/xam_party.cpp",
        "src/kernel/xam/xam_task.cpp",
        "src/kernel/xam/xam_ui.cpp",
        "src/kernel/xam/xam_user.cpp",
        "src/kernel/xam/xam_video.cpp",
        "src/kernel/xam/xam_voice.cpp",
        "src/kernel/xam/xam_misc.cpp",
        "src/kernel/xam/apps/xam_app.cpp",
        "src/kernel/xam/apps/xgi_app.cpp",
        "src/kernel/xam/apps/xlivebase_app.cpp",
        "src/kernel/xam/apps/xmp_app.cpp",
        "src/kernel/xbdm/xbdm_module.cpp",
        "src/kernel/xbdm/xbdm_misc.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_crypt.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_debug.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_error.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_hal.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_hid.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_io.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_io_info.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_memory.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_misc.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_module.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_modules.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_ob.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_rtl.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_strings.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_threading.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_video.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_xconfig.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_audio.cpp",
        "src/kernel/xboxkrnl/xboxkrnl_audio_xma.cpp",
        "src/kernel/crt/heap.cpp",
        "src/kernel/crt/file.cpp",
        "src/kernel/crt/memory.cpp",
        "src/kernel/crt/string.cpp",
        "src/kernel/crt/threading.cpp",
        # Audio core (non-SDL, non-FFmpeg XMA yet)
        "src/audio/audio_driver.cpp",
        "src/audio/audio_system.cpp",
        "src/audio/downmix.cpp",
        "src/audio/xma_register_file.cpp",
        "src/audio/nop/nop_audio_system.cpp",
        # Input core (non-SDL)
        "src/input/input_system.cpp",
        "src/input/ffb_trace.cpp",
        "src/input/pad_remap.cpp",
        "src/input/device_assignment.cpp",
        "src/input/state_merge.cpp",
        "src/input/dualsense.cpp",
        "src/input/xinputd_ffb.cpp",
        "src/input/mnk/mnk_input_driver.cpp",
        "src/input/nop/nop_input_driver.cpp",
        # UI helpers needed by kernel & graphics
        "src/ui/image_decode.cpp",
        "src/ui/window.cpp",
        "src/ui/windowed_app_context.cpp",
        "src/ui/presenter.cpp",
        "src/ui/graphics_util.cpp",
    ]
    rt_jobs, rt_objs = add_jobs(sys_cpps, "rexrt", GXX, cxx_sdk, "rt")

    # Thirdparty C/C++ needed by runtime
    tp_c_jobs1, tp_c_objs1 = add_jobs(
        ["thirdparty/aes_128/aes.c", "thirdparty/libmspack/libmspack/mspack/lzxd.c"],
        "rex3p", GCC, c_3p, "3p",
    )
    tp_c_jobs2, tp_c_objs2 = add_jobs(
        ["thirdparty/o1heap/o1heap/o1heap.c"],
        "rex3p", GCC, c_3p, "3p",
        [f'-DO1HEAP_CONFIG_HEADER="{(SDK / "include" / "rex" / "o1heap_config.h").as_posix()}"'],
    )
    imgui_jobs, imgui_objs = add_jobs(
        [
            "thirdparty/imgui/imgui.cpp",
            "thirdparty/imgui/imgui_draw.cpp",
            "thirdparty/imgui/imgui_tables.cpp",
            "thirdparty/imgui/imgui_widgets.cpp",
        ],
        "rex3p", GXX, cxx_3p, "imgui",
    )
    rt_jobs += tp_c_jobs1 + tp_c_jobs2 + imgui_jobs
    rt_objs += tp_c_objs1 + tp_c_objs2 + imgui_objs

    # 4b. librexgraphics_switch.a (ShiftGlue Xenos PM4 CommandProcessor, RegisterFile,
    #     PrimitiveProcessor, FH1 resolve/list/shader-cache helpers, NullGraphicsSystem)
    gfx_cpps = [
        "src/graphics/flags.cpp",
        "src/graphics/register_file.cpp",
        "src/graphics/registers.cpp",
        "src/graphics/pipeline/shader/shader.cpp",
        "src/graphics/format/ucode.cpp",
        "src/graphics/graphics_system.cpp",
        "src/graphics/command_processor.cpp",
        "src/graphics/d3d_census_decoder.cpp",
        "src/graphics/d3d_draw_path.cpp",
        "src/graphics/d3d_list_compiler.cpp",
        "src/graphics/d3d_shader_cache.cpp",
        "src/graphics/fh1_depth_overwrite.cpp",
        "src/graphics/fh1_edram_resolve.cpp",
        "src/graphics/fh1_frame_dump.cpp",
        "src/graphics/fh1_frame_replay.cpp",
        "src/graphics/fh1_shader_pack.cpp",
        "src/graphics/util/draw_extent_estimator.cpp",
        "src/graphics/util/draw.cpp",
        "src/graphics/primitive_processor.cpp",
        "src/graphics/shared_memory.cpp",
        "src/graphics/pipeline/texture/cache.cpp",
        "src/graphics/pipeline/texture/replacement.cpp",
        "src/graphics/cube_lut.cpp",
        "src/graphics/pipeline/shader/interpreter.cpp",
        "src/graphics/null/graphics_system.cpp",
    ]
    gfx_jobs, gfx_objs = add_jobs(
        gfx_cpps, "rexgfx", GXX, cxx_sdk, "gfx",
        ["-isystem", str(SDK / "thirdparty" / "renderdoc")],
    )

    # 4c. libfh1_deko3d_xenos.a (Real ShiftGlue GraphicsSystem + CommandProcessor + SlabPool
    #     + ShaderPack + TextureCache + EDRAM RtCache)
    dkx_jobs, dkx_objs = add_jobs(
        [
            plat_src / "deko3d_slab_pool.cpp",
            plat_src / "deko3d_shader_pack.cpp",
            plat_src / "deko3d_texture_cache.cpp",
            plat_src / "deko3d_rt_cache.cpp",
            plat_src / "deko3d_command_processor.cpp",
        ],
        "dkx", GXX, cxx_strict, "dkx", ["-I", str(plat_src)],
    )

    # 5. m3-deko3d-backend-skeleton
    deko_src = DEKO_DIR / "source"
    deko_out = DEKO_DIR / "build-native"
    deko_out.mkdir(exist_ok=True)
    for stage, name in [("vert", "triangle_vsh"), ("frag", "color_fsh")]:
        glsl = deko_src / f"{name}.glsl"
        dksh = deko_src / f"{name}.dksh"
        if needs_rebuild(glsl, dksh, force):
            run_checked([str(UAM), "-s", stage, "-o", str(dksh), str(glsl)], env, f"uam {name}.glsl")

    deko_jobs = []
    deko_objs = []
    for cpp in ["deko3d_init.cpp", "fh1_nv_errnotify_wrap.cpp", "deko3d_graphics_system.cpp"]:
        src = deko_src / cpp
        obj = deko_out / (cpp[:-4] + ".o")
        deko_jobs.append(([str(GXX)] + cxx_strict + ["-I", str(deko_src), "-c", str(src), "-o", str(obj)],
                          f"deko3d/{cpp}", src, obj))
        deko_objs.append(obj)
    deko_main_src = deko_src / "main.cpp"
    deko_main_obj = deko_out / "main.o"
    deko_jobs.append(([str(GXX)] + cxx_strict + ["-I", str(deko_src), "-c", str(deko_main_src), "-o", str(deko_main_obj)],
                      "deko3d/main.cpp", deko_main_src, deko_main_obj))

    # Selftest + deko3d Xenos Render Test
    st_src = plat_src / "selftest_main.cpp"
    st_obj = plat_out / "selftest_main.o"
    rt_test_src = plat_src / "deko3d_render_test_main.cpp"
    rt_test_obj = plat_out / "deko3d_render_test_main.o"
    st_jobs = [
        ([str(GXX)] + cxx_strict + [
            "-I", str(plat_src),
            "-I", str(SDK / "thirdparty" / "FFmpeg"),
            "-c", str(st_src), "-o", str(st_obj),
        ], "selftest_main.cpp", st_src, st_obj),
        ([str(GXX)] + cxx_strict + ["-I", str(plat_src), "-c", str(rt_test_src), "-o", str(rt_test_obj)],
         "deko3d_render_test_main.cpp", rt_test_src, rt_test_obj),
    ]

    # Compile everything in parallel!
    compile_batch(plat_jobs + core_jobs + fs_jobs + rt_jobs + gfx_jobs + dkx_jobs + deko_jobs + st_jobs, env, force=force)

    # Archive static libraries
    plat_lib = plat_out / "libfh1_switch_platform.a"
    core_lib = plat_out / "librexcore_switch.a"
    fs_lib = plat_out / "librexfilesystem_switch.a"
    rt_lib = plat_out / "librexruntime_switch.a"
    gfx_lib = plat_out / "librexgraphics_switch.a"
    dkx_lib = plat_out / "libfh1_deko3d_xenos.a"
    deko_lib = deko_out / "libdeko3d_backend.a"

    run_checked([str(AR), "rcs", str(plat_lib)] + [str(o) for o in plat_objs], env, "ar libfh1_switch_platform.a")
    run_checked([str(AR), "rcs", str(core_lib)] + [str(o) for o in core_objs], env, "ar librexcore_switch.a")
    run_checked([str(AR), "rcs", str(fs_lib)] + [str(o) for o in fs_objs], env, "ar librexfilesystem_switch.a")
    run_checked([str(AR), "rcs", str(rt_lib)] + [str(o) for o in rt_objs], env, "ar librexruntime_switch.a")
    run_checked([str(AR), "rcs", str(gfx_lib)] + [str(o) for o in gfx_objs], env, "ar librexgraphics_switch.a")
    run_checked([str(AR), "rcs", str(dkx_lib)] + [str(o) for o in dkx_objs], env, "ar libfh1_deko3d_xenos.a")
    run_checked([str(AR), "rcs", str(deko_lib)] + [str(o) for o in deko_objs], env, "ar libdeko3d_backend.a")

    link_flags = [
        f"-specs={DKP}\\libnx\\switch.specs",
        "-Wl,-z,nopack-relative-relocs",
        "-Wl,--gc-sections",
        "-L", str(DKP / "libnx" / "lib"),
        "-L", str(DKP / "portlibs" / "switch" / "lib"),
    ] + arch

    # Link m3-deko3d-backend-skeleton.nro
    deko_elf = deko_out / "m3-deko3d-backend-skeleton.elf"
    deko_nro = deko_out / "m3-deko3d-backend-skeleton.nro"
    run_checked([str(GXX)] + link_flags + ["-o", str(deko_elf), str(deko_main_obj), str(deko_lib), "-ldeko3dd", "-lnx"],
                env, "link m3-deko3d-backend-skeleton.elf")
    run_checked([str(ELF2NRO), str(deko_elf), str(deko_nro)], env, "elf2nro m3-deko3d-backend-skeleton.nro")

    # Link switch-platform-selftest.nro (links full ShiftGlue runtime + Xenos GPU + deko3d + FFmpeg XMA!)
    st_elf = plat_out / "switch-platform-selftest.elf"
    st_nro = plat_out / "switch-platform-selftest.nro"
    ffmpeg_lib = plat_out / "libffmpeg_xma_switch.a"
    st_libs = [str(plat_lib), str(dkx_lib), str(gfx_lib), str(rt_lib), str(fs_lib), str(core_lib)]
    if ffmpeg_lib.exists():
        st_libs.append(str(ffmpeg_lib))
    run_checked(
        [str(GXX)] + link_flags + [
            "-Wl,-u,fh1_neon_exception_trampoline_anchor",
            "-Wl,--wrap=nvGpuChannelGetErrorNotification",
            "-Wl,--wrap=dkCmdBufBindStorageBuffers",
            "-Wl,--wrap=dkCmdBufBindBlendStates",
            "-o", str(st_elf), str(st_obj),
            "-Wl,--start-group",
        ] + st_libs + [
            "-Wl,--end-group",
            "-ldeko3d", "-lnx",
        ],
        env, "link switch-platform-selftest.elf",
    )
    run_checked([str(ELF2NRO), str(st_elf), str(st_nro)], env, "elf2nro switch-platform-selftest.nro")

    # Link deko3d-xenos-render-test.nro (end-to-end PM4 -> Maxwell draw -> resolve -> swap -> pixel readback!)
    rt_test_elf = plat_out / "deko3d-xenos-render-test.elf"
    rt_test_nro = plat_out / "deko3d-xenos-render-test.nro"
    run_checked(
        [str(GXX)] + link_flags + [
            "-Wl,-u,fh1_neon_exception_trampoline_anchor",
            "-Wl,--wrap=nvGpuChannelGetErrorNotification",
            "-Wl,--wrap=dkCmdBufBindStorageBuffers",
            "-Wl,--wrap=dkCmdBufBindBlendStates",
            "-o", str(rt_test_elf), str(rt_test_obj),
            "-Wl,--start-group",
            str(plat_lib), str(dkx_lib), str(gfx_lib), str(rt_lib), str(fs_lib), str(core_lib),
            "-Wl,--end-group",
            "-ldeko3d", "-lnx",
        ],
        env, "link deko3d-xenos-render-test.elf",
    )
    run_checked([str(ELF2NRO), str(rt_test_elf), str(rt_test_nro)], env, "elf2nro deko3d-xenos-render-test.nro")

    dt = time.monotonic() - t0
    print(f"\n=== BUILD SUMMARY ({dt:.1f}s) ===")
    for p in [plat_lib, core_lib, fs_lib, rt_lib, gfx_lib, dkx_lib, deko_lib, deko_nro, st_nro, rt_test_nro]:
        print(f"  {p.stat().st_size:10,d} B  {p}")


if __name__ == "__main__":
    main()
