// SPDX-License-Identifier: BSD-3-Clause
// fh1_switch_main.cpp -- Nintendo Switch native 60 FPS entrypoint for Forza
// Horizon 1 static recompilation (pinyon-shift v0.9.5 + ShiftGlue + native
// deko3d + libnx + ARM64 NEON FFmpeg XMA).

#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <filesystem>
#include <fstream>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include <switch.h>

#include <rex/cvar.h>
#include <rex/filesystem.h>
#include <rex/image_info.h>
#include <rex/input/device_assignment.h>
#include <rex/input/input_system.h>
#include <rex/kernel/init.h>
#include <rex/kernel/xboxkrnl/io.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/gpu_plugin.h>
#include <rex/system/kernel_state.h>
#include <rex/system/thread_state.h>
#include <rex/system/xam/content_manager.h>
#include <rex/system/xthread.h>
#include <spdlog/sinks/base_sink.h>

#include "deko3d_command_processor.h"
#include "fh1_boot_splash.h"
#include "guest_memory_switch.h"
#include "switch_audio_system.h"
#include "switch_xam_ui.h"

#include "audio_mix.h"
#include "cheats.h"
#include "guest_native/retire_code.h"
#include "hud_toggle.h"
#include "mod/mod_host.h"
#include "mod/overlay_device.h"
#include "native_renderer/graphics_hooks.h"
#include "native_renderer/guest_output_renderer.h"
#include "pinyon_shift_diagnostics.h"
#include "pinyon_shift_runtime_hooks.h"
#include "save/car_cards.h"
#include "save_backups.h"

// Explicit dynamic Switch heap policy: give Horizon OS all available app RAM
// (matching AC-SWITCH / libnx Title Takeover best practices).
extern "C" {
std::uint64_t __nx_heap_size = 0;
}

// Defined by generated default/pinyon_shift_init.cpp
extern const rex::PPCImageInfo PPCImageConfig;

// Statically linked & localized recompiled facade modules (speech & xmedia)
namespace rex::runtime {
class IModuleRegistrar;
}
extern "C" {
extern char _start[];
extern u32 __nx_applet_type;
void __libnx_init_time(void);
void __libnx_init_cwd(void);
void __attribute__((weak)) __nx_win_init(void);
void __attribute__((weak)) userAppInit(void);

// Strong override of libnx's weak __appInit() so we acquire our real KProcess
// handle via loopback svcCreateSession STRICTLY BEFORE smInitialize() opens
// "sm:" and consumes Horizon OS ResourceLimitGroup_Application's single
// LimitableResource_SessionCountMax (1/1) slot! Both loopback session ends are
// closed synchronously before smInitialize() runs, restoring the quota to 0/1.
void __appInit(void) {
  fh1::switch_mem::fh1_acquire_own_process_handle_early();

  Result rc = smInitialize();
  if (R_FAILED(rc))
    diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_SM));

  if (hosversionGet() == 0) {
    rc = setsysInitialize();
    if (R_SUCCEEDED(rc)) {
      SetSysFirmwareVersion fw;
      rc = setsysGetFirmwareVersion(&fw);
      if (R_SUCCEEDED(rc))
        hosversionSet(MAKEHOSVERSION(fw.major, fw.minor, fw.micro));
      setsysExit();
    }
  }

  rc = appletInitialize();
  if (R_FAILED(rc))
    diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_AM));

  if (__nx_applet_type != AppletType_None) {
    rc = hidInitialize();
    if (R_FAILED(rc))
      diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_HID));
  }

  rc = timeInitialize();
  if (R_FAILED(rc))
    diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_Time));

  __libnx_init_time();

  rc = fsInitialize();
  if (R_FAILED(rc))
    diagAbortWithResult(MAKERESULT(Module_Libnx, LibnxError_InitFail_FS));

  fsdevMountSdmc();
  __libnx_init_cwd();

  if (&__nx_win_init) __nx_win_init();
  if (&userAppInit) userAppInit();
}
void fh1_switch_boot_log_init();
void fh1_switch_boot_log_line(const char* line);
[[noreturn]] void __real_abort();
[[noreturn]] void __real___assert_func(const char* file, int line, const char* func, const char* expr);

[[noreturn]] void __wrap_abort() {
  const uintptr_t lr = reinterpret_cast<uintptr_t>(__builtin_return_address(0));
  const uintptr_t base = reinterpret_cast<uintptr_t>(_start);
  const uint64_t lr_off = (lr >= base) ? static_cast<uint64_t>(lr - base) : 0ULL;
  ::Thread* self = threadGetSelf();
  const uint32_t th = self ? static_cast<uint32_t>(self->handle) : 0u;
  uint32_t guest_lr = 0u;
  if (auto* ts = rex::runtime::ThreadState::Get()) {
    if (auto* ctx = ts->context()) {
      guest_lr = static_cast<uint32_t>(ctx->lr);
    }
  }
  char buf[256];
  const int n = std::snprintf(
      buf, sizeof(buf),
      "[fh1-switch] fatal.abort lr=0x%016llX lr_off=0x%llX thr=0x%X guest_lr=0x%08X",
      static_cast<unsigned long long>(lr), static_cast<unsigned long long>(lr_off),
      th, guest_lr);
  if (n > 0) {
    svcOutputDebugString(buf, static_cast<u64>(std::min<int>(n, static_cast<int>(sizeof(buf) - 1))));
  }
  fh1_switch_boot_log_line(buf);
  __real_abort();
}

[[noreturn]] void __wrap___assert_func(const char* file, int line, const char* func,
                                       const char* expr) {
  char buf[384];
  const int n = std::snprintf(
      buf, sizeof(buf),
      "[fh1-switch] fatal.c_assert %s:%d fn=%s expr=(%s)",
      file ? file : "?", line, func ? func : "?", expr ? expr : "?");
  if (n > 0) {
    svcOutputDebugString(buf, static_cast<u64>(std::min<int>(n, static_cast<int>(sizeof(buf) - 1))));
  }
  fh1_switch_boot_log_line(buf);
  __real___assert_func(file, line, func, expr);
}

void ReXModule_Register_speech(rex::runtime::IModuleRegistrar* registrar);
const rex::PPCImageInfo* ReXModule_GetImageInfo_speech();
void ReXModule_Register_xmedia(rex::runtime::IModuleRegistrar* registrar);
const rex::PPCImageInfo* ReXModule_GetImageInfo_xmedia();
}

namespace fh1::switch_platform {
void RegisterStaticRecompiledModule(const char* shared_lib_name,
                                    void* register_fn,
                                    void* get_image_info_fn);
void SaveVfsIndexCache();
void GetIoBlockCacheStats(uint64_t* out_hits, uint64_t* out_misses,
                          uint64_t* out_blocks_resident);
void SetRomfs2Mounted(bool mounted);
}

// ============================================================================
// Switch Implementation of pinyon_shift::diagnostics
// ============================================================================
namespace pinyon_shift::diagnostics {

namespace {
std::mutex& LogMutex() {
  static std::mutex m;
  return m;
}
std::filesystem::path g_state_root("sdmc:/switch/fh1");
std::string g_session_id("switch-v095-60fps");
}  // namespace

bool InitializeEarly() {
  rex::filesystem::CreateDirectories(g_state_root / "user");
  rex::filesystem::CreateDirectories(g_state_root / "cache");
  rex::filesystem::CreateDirectories(g_state_root / "logs");
  fh1_switch_boot_log_init();
  return true;
}

void RefreshCrashReporter() {}

const std::filesystem::path& StateRoot() { return g_state_root; }
const std::string& SessionId() { return g_session_id; }

std::optional<std::filesystem::path> EnvironmentPath(const char* /*name*/) {
  return std::nullopt;
}

std::string BuildLabel() {
  return "FH1-Switch v0.9.5-60fps (deko3d + libnx + FFmpeg-XMA ARM64)";
}

void RecordEvent(std::string_view event, std::span<const Field> fields) {
  std::string line = "[fh1-switch] ";
  line.append(event);
  for (const auto& kv : fields) {
    line.push_back(' ');
    line.append(kv.first);
    line.push_back('=');
    line.append(kv.second);
  }
  line.push_back('\n');
  {
    std::lock_guard<std::mutex> lock(LogMutex());
    std::fputs(line.c_str(), stdout);
    std::fflush(stdout);
  }
  fh1_switch_boot_log_line(line.c_str());
}

void RecordEvent(std::string_view event, std::initializer_list<Field> fields) {
  RecordEvent(event, std::span<const Field>(fields.begin(), fields.size()));
}

}  // namespace pinyon_shift::diagnostics

namespace {

struct SwitchConfig {
  std::string game_root = "sdmc:/switch/fh1/game_root";
  std::string user_root = "sdmc:/switch/fh1/user";
  std::string cache_root = "sdmc:/switch/fh1/cache";
  std::string gpu_backend = "deko3d";
  std::string preset = "auto";  // auto | 60fps_handheld | 60fps_docked | 60fps_720p | 30fps_quality

  // Core 60 FPS & minimum-latency performance knobs (defaults filled by preset).
  int render_fps_limit = 60;
  std::string scene_size = "960x540";
  bool fsr = true;
  double fsr_sharpness = 0.75;
  bool shadows = false;
  double env_map_rate = 0.0625;
  double lod_distance_scale = 6.0;
  double secondary_lod_scale = 4.0;
  double small_cull_px = 28.0;
  int d3d_slice = 0;
  bool vsync = false;
  bool gpu_record_thread = false;
  bool fmod_stereo = true;
  bool fmod_reverb = false;
  bool native_scene_cull = true;
  int ai_physics_interval = 1;
  int ui_update_interval = 1;
  int audio_update_interval = 3;

  bool skip_opening_movies = false;
  bool fast_load_boost = true;
  bool gpu_boost = true;
  bool fxaa = false;
  int max_anisotropy = 2;
  int max_tex_size = 0;
  bool direct_ubo = false;
  bool tiled_cache = false;
  bool skip_dead_bloom = true;
  bool skip_dead_velocity = true;
  bool save_backups = true;
  bool allow_no_takeover = false;
  bool offscreen_present = false;
  bool dump_frame_ppm = false;
  bool autotest_input = false;
  bool eager_mirror_map = false;
  std::string enabled_mods;

  // Track explicit user overrides so presets don't clobber explicit cfg lines.
  bool auto_preset = false;
  bool has_fps = false;
  bool has_scene_size = false;
  bool has_fsr = false;
  bool has_fsr_sharpness = false;
  bool has_shadows = false;
  bool has_env_map_rate = false;
  bool has_lod_scale = false;
  bool has_sec_lod_scale = false;
  bool has_small_cull_px = false;
  bool has_ai_phys = false;
  bool has_ui_int = false;
  bool has_audio_int = false;
  bool has_fmod_reverb = false;
  bool has_fxaa = false;
  bool has_aniso = false;
  bool has_max_tex_size = false;
  bool has_skip_movies = false;
  bool has_vsync = false;
};

void ApplyPresetDefaults(SwitchConfig& cfg, bool is_docked) {
  std::string eff = cfg.preset;
  if (eff == "auto" || eff.empty()) {
    cfg.auto_preset = true;
    eff = is_docked ? "60fps_docked" : "60fps_handheld";
  }
  cfg.preset = eff;

  if (eff == "30fps_quality") {
    if (!cfg.has_fps)           cfg.render_fps_limit = 30;
    if (!cfg.has_scene_size)    cfg.scene_size = "";
    if (!cfg.has_fsr)           cfg.fsr = false;
    if (!cfg.has_fsr_sharpness) cfg.fsr_sharpness = 0.0;
    if (!cfg.has_shadows)       cfg.shadows = true;
    if (!cfg.has_env_map_rate)  cfg.env_map_rate = 0.25;
    if (!cfg.has_lod_scale)     cfg.lod_distance_scale = 1.0;
    if (!cfg.has_sec_lod_scale) cfg.secondary_lod_scale = 1.0;
    if (!cfg.has_small_cull_px) cfg.small_cull_px = 0.0;
    if (!cfg.has_ai_phys)       cfg.ai_physics_interval = 1;
    if (!cfg.has_ui_int)        cfg.ui_update_interval = 1;
    if (!cfg.has_audio_int)     cfg.audio_update_interval = 1;
    if (!cfg.has_fmod_reverb)   cfg.fmod_reverb = true;
    if (!cfg.has_fxaa)          cfg.fxaa = true;
    if (!cfg.has_aniso)         cfg.max_anisotropy = 8;
    if (!cfg.has_max_tex_size)  cfg.max_tex_size = 0;
    if (!cfg.has_vsync)         cfg.vsync = true;
  } else if (eff == "60fps_720p") {
    // Pure native 1280x720 60 FPS profile (zero resolution scaling).
    if (!cfg.has_fps)           cfg.render_fps_limit = 60;
    if (!cfg.has_scene_size)    cfg.scene_size = "";
    if (!cfg.has_fsr)           cfg.fsr = false;
    if (!cfg.has_fsr_sharpness) cfg.fsr_sharpness = 0.0;
    if (!cfg.has_shadows)       cfg.shadows = false;
    if (!cfg.has_env_map_rate)  cfg.env_map_rate = 0.125;
    if (!cfg.has_lod_scale)     cfg.lod_distance_scale = 6.0;
    if (!cfg.has_sec_lod_scale) cfg.secondary_lod_scale = 4.0;
    if (!cfg.has_small_cull_px) cfg.small_cull_px = 24.0;
    if (!cfg.has_ai_phys)       cfg.ai_physics_interval = 1;
    if (!cfg.has_ui_int)        cfg.ui_update_interval = 1;
    if (!cfg.has_audio_int)     cfg.audio_update_interval = 2;
    if (!cfg.has_fmod_reverb)   cfg.fmod_reverb = false;
    if (!cfg.has_fxaa)          cfg.fxaa = false;
    if (!cfg.has_aniso)         cfg.max_anisotropy = 4;
    if (!cfg.has_max_tex_size)  cfg.max_tex_size = 0;
    if (!cfg.has_vsync)         cfg.vsync = false;
  } else if (eff == "60fps_docked") {
    // Minimum-latency locked 60 FPS docked profile (768 MHz Maxwell / 1600 MHz EMC):
    // 1120x630 (14x80 x 14x45 EDRAM aligned, 23.4% fewer shaded pixels) +
    // AMD MIT FSR 1.0 Ultra-Quality EASU+RCAS -> crisp 1280x720 (movies/map stay native 720p).
    if (!cfg.has_fps)           cfg.render_fps_limit = 60;
    if (!cfg.has_scene_size)    cfg.scene_size = "1120x630";
    if (!cfg.has_fsr)           cfg.fsr = true;
    if (!cfg.has_fsr_sharpness) cfg.fsr_sharpness = 0.65;
    if (!cfg.has_shadows)       cfg.shadows = false;
    if (!cfg.has_env_map_rate)  cfg.env_map_rate = 0.125;
    if (!cfg.has_lod_scale)     cfg.lod_distance_scale = 5.0;
    if (!cfg.has_sec_lod_scale) cfg.secondary_lod_scale = 3.5;
    if (!cfg.has_small_cull_px) cfg.small_cull_px = 20.0;
    if (!cfg.has_ai_phys)       cfg.ai_physics_interval = 1;
    if (!cfg.has_ui_int)        cfg.ui_update_interval = 1;
    if (!cfg.has_audio_int)     cfg.audio_update_interval = 2;
    if (!cfg.has_fmod_reverb)   cfg.fmod_reverb = false;
    if (!cfg.has_fxaa)          cfg.fxaa = false;
    if (!cfg.has_aniso)         cfg.max_anisotropy = 4;
    if (!cfg.has_max_tex_size)  cfg.max_tex_size = 0;
    if (!cfg.has_vsync)         cfg.vsync = false;
  } else {
    // Default: 60fps_handheld (and alias 60fps_540p) -- Pass 35 minimum-latency
    // locked 60 FPS handheld profile (460.8 MHz Maxwell / 1600 MHz EMC):
    //   - 960x540 (12x80 x 12x45 EDRAM aligned, 43.75% fewer shaded pixels)
    //   - AMD MIT FSR 1.0 (12-tap EASU + 5-tap RCAS sharp=0.75) -> crisp 1280x720
    //   - Native 1280x720 auto-bypass on Bink opening movies & World Map
    //   - Zero frame-generation lag (kFramesInFlight=2, vsync=0, 60 Hz physics/UI/input)
    if (!cfg.has_fps)           cfg.render_fps_limit = 60;
    if (!cfg.has_scene_size)    cfg.scene_size = "960x540";
    if (!cfg.has_fsr)           cfg.fsr = true;
    if (!cfg.has_fsr_sharpness) cfg.fsr_sharpness = 0.75;
    if (!cfg.has_shadows)       cfg.shadows = false;
    if (!cfg.has_env_map_rate)  cfg.env_map_rate = 0.0625;
    if (!cfg.has_lod_scale)     cfg.lod_distance_scale = 6.0;
    if (!cfg.has_sec_lod_scale) cfg.secondary_lod_scale = 4.0;
    if (!cfg.has_small_cull_px) cfg.small_cull_px = 28.0;
    if (!cfg.has_ai_phys)       cfg.ai_physics_interval = 1;
    if (!cfg.has_ui_int)        cfg.ui_update_interval = 1;
    if (!cfg.has_audio_int)     cfg.audio_update_interval = 3;
    if (!cfg.has_fmod_reverb)   cfg.fmod_reverb = false;
    if (!cfg.has_fxaa)          cfg.fxaa = false;
    if (!cfg.has_aniso)         cfg.max_anisotropy = 2;
    if (!cfg.has_max_tex_size)  cfg.max_tex_size = 0;
    if (!cfg.has_vsync)         cfg.vsync = false;
  }
}

bool LoadSwitchConfigFile(const char* path, SwitchConfig& cfg) {
  std::ifstream ifs(path);
  if (!ifs) return false;
  std::string line;
  while (std::getline(ifs, line)) {
    // Strip full-line and inline '#' comments so uncommented overrides with
    // trailing descriptions (e.g. "fxaa=1 # ...") parse cleanly.
    const auto hash = line.find('#');
    if (hash != std::string::npos) line.resize(hash);
    const auto eq = line.find('=');
    if (eq == std::string::npos) continue;
    std::string k = line.substr(0, eq);
    std::string v = line.substr(eq + 1);
    auto trim = [](std::string& s) {
      while (!s.empty() &&
             (s.front() == ' ' || s.front() == '\t' || s.front() == '\r' || s.front() == '\n')) {
        s.erase(s.begin());
      }
      while (!s.empty() &&
             (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '\n')) {
        s.pop_back();
      }
    };
    trim(k);
    trim(v);
    if (k.empty()) continue;
    const bool bval = (v == "1" || v == "true");
    if (k == "game_root") cfg.game_root = v;
    else if (k == "user_root") cfg.user_root = v;
    else if (k == "cache_root") cfg.cache_root = v;
    else if (k == "gpu_backend") cfg.gpu_backend = v;
    else if (k == "preset") cfg.preset = v;
    else if (k == "render_fps_limit") { cfg.render_fps_limit = std::atoi(v.c_str()); cfg.has_fps = true; }
    else if (k == "scene_size") { cfg.scene_size = (v == "720p" || v == "native") ? "" : v; cfg.has_scene_size = true; }
    else if (k == "fsr") { cfg.fsr = bval; cfg.has_fsr = true; }
    else if (k == "fsr_sharpness") { cfg.fsr_sharpness = std::clamp(std::atof(v.c_str()), 0.0, 1.0); cfg.has_fsr_sharpness = true; }
    else if (k == "shadows") { cfg.shadows = bval; cfg.has_shadows = true; }
    else if (k == "env_map_rate") { cfg.env_map_rate = std::atof(v.c_str()); cfg.has_env_map_rate = true; }
    else if (k == "lod_distance_scale") { cfg.lod_distance_scale = std::atof(v.c_str()); cfg.has_lod_scale = true; }
    else if (k == "secondary_lod_scale") { cfg.secondary_lod_scale = std::atof(v.c_str()); cfg.has_sec_lod_scale = true; }
    else if (k == "small_cull_px") { cfg.small_cull_px = std::atof(v.c_str()); cfg.has_small_cull_px = true; }
    else if (k == "d3d_slice") { cfg.d3d_slice = std::clamp(std::atoi(v.c_str()), 0, 2); }
    else if (k == "vsync") { cfg.vsync = bval; cfg.has_vsync = true; }
    else if (k == "gpu_record_thread") cfg.gpu_record_thread = bval;
    else if (k == "fmod_stereo") cfg.fmod_stereo = bval;
    else if (k == "fmod_reverb") { cfg.fmod_reverb = bval; cfg.has_fmod_reverb = true; }
    else if (k == "native_scene_cull") cfg.native_scene_cull = bval;
    else if (k == "ai_physics_interval") { cfg.ai_physics_interval = std::max(1, std::atoi(v.c_str())); cfg.has_ai_phys = true; }
    else if (k == "ui_update_interval") { cfg.ui_update_interval = std::max(1, std::atoi(v.c_str())); cfg.has_ui_int = true; }
    else if (k == "audio_update_interval") { cfg.audio_update_interval = std::max(1, std::atoi(v.c_str())); cfg.has_audio_int = true; }
    else if (k == "skip_opening_movies") { cfg.skip_opening_movies = bval; cfg.has_skip_movies = true; }
    else if (k == "fast_load_boost") cfg.fast_load_boost = bval;
    else if (k == "gpu_boost") cfg.gpu_boost = bval;
    else if (k == "fxaa") { cfg.fxaa = bval; cfg.has_fxaa = true; }
    else if (k == "max_anisotropy") { cfg.max_anisotropy = std::clamp(std::atoi(v.c_str()), 1, 16); cfg.has_aniso = true; }
    else if (k == "max_tex_size") { cfg.max_tex_size = std::clamp(std::atoi(v.c_str()), 0, 2048); cfg.has_max_tex_size = true; }
    else if (k == "direct_ubo") cfg.direct_ubo = bval;
    else if (k == "tiled_cache") cfg.tiled_cache = bval;
    else if (k == "skip_dead_bloom") cfg.skip_dead_bloom = bval;
    else if (k == "skip_dead_velocity") cfg.skip_dead_velocity = bval;
    else if (k == "save_backups") cfg.save_backups = bval;
    else if (k == "allow_no_takeover") cfg.allow_no_takeover = bval;
    else if (k == "offscreen_present") cfg.offscreen_present = bval;
    else if (k == "dump_frame_ppm") cfg.dump_frame_ppm = bval;
    else if (k == "autotest_input") cfg.autotest_input = bval;
    else if (k == "eager_mirror_map") cfg.eager_mirror_map = bval;
    else if (k == "enabled_mods") cfg.enabled_mods = v;
  }
  return true;
}

void LogLine(const char* msg) {
  pinyon_shift::diagnostics::RecordEvent(msg);
}

struct AppletHookState {
  fh1::switch_platform::SwitchAppContext* app_ctx = nullptr;
  bool apm_ok = false;
  bool gpu_boost = true;
  std::atomic<bool> reboost_pending{false};
};

void OnSwitchAppletHook(AppletHookType hook, void* param) {
  auto* st = static_cast<AppletHookState*>(param);
  if (!st) return;
  if (hook == AppletHookType_OnExitRequest) {
    if (st->app_ctx) st->app_ctx->QuitFromUIThread();
  } else if (hook == AppletHookType_OnResume ||
             (hook == AppletHookType_OnFocusState &&
              appletGetFocusState() == AppletFocusState_InFocus)) {
    // Re-apply official Switch GPU boost profiles after Sleep/Wake or HOME return.
    if (st->apm_ok && st->gpu_boost) {
      st->reboost_pending.store(true, std::memory_order_release);
    }
  }
}

class SwitchBootLogSink final : public spdlog::sinks::base_sink<std::mutex> {
 protected:
  void sink_it_(const spdlog::details::log_msg& msg) override {
    const bool is_crit = (msg.level >= spdlog::level::critical);
    if (!is_crit) {
      const uint32_t n = err_count_.fetch_add(1, std::memory_order_relaxed);
      if (n >= 128u) return;
    }
    const char* lvl = is_crit ? "crit" : "err";
    std::string line = "[fh1-switch] rex.";
    line.append(lvl);
    line.append(" [");
    line.append(msg.logger_name.data(), msg.logger_name.size());
    line.append("] ");
    const size_t max_payload = 384u;
    const size_t len = std::min<size_t>(msg.payload.size(), max_payload);
    line.append(msg.payload.data(), len);
    for (char& c : line) {
      if (c == '\r' || c == '\n') c = ' ';
    }
    fh1_switch_boot_log_line(line.c_str());
  }
  void flush_() override {}

 private:
  std::atomic<uint32_t> err_count_{0};
};

}  // namespace

// Zero-pad .tdata bytes [0x010..0x210] so libnx's ThreadVars::tls_tp
// (TPIDRRO_EL0 + 0x1F8) always has 0 at +0x1A8 (where Horizon emulators inspect
// nn::os::ThreadType::name_pointer), avoiding invalid-pointer crashes without
// affecting real Switch hardware (512 B per thread, zero runtime cost).
alignas(16) __attribute__((used)) thread_local uint8_t g_tls_nn_threadtype_pad[512] = {1};

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  volatile uint8_t tls_pad_anchor = g_tls_nn_threadtype_pad[0];
  (void)tls_pad_anchor;

  pinyon_shift::diagnostics::InitializeEarly();
  {
    auto sink = std::make_shared<SwitchBootLogSink>();
    sink->set_level(spdlog::level::err);
    rex::LogConfig log_cfg;
    log_cfg.default_level = spdlog::level::err;
    log_cfg.flush_level = spdlog::level::err;
    log_cfg.log_to_console = false;
    log_cfg.extra_sinks.push_back(std::move(sink));
    rex::InitLogging(log_cfg);
  }
  std::set_terminate([]() {
    const char* what = "unknown";
    try {
      if (auto ep = std::current_exception()) {
        std::rethrow_exception(ep);
      }
    } catch (const std::exception& e) {
      what = e.what() ? e.what() : "std::exception";
    } catch (...) {
      what = "non-std-exception";
    }
    uint32_t guest_lr = 0u;
    if (auto* ts = rex::runtime::ThreadState::Get()) {
      if (auto* ctx = ts->context()) {
        guest_lr = static_cast<uint32_t>(ctx->lr);
      }
    }
    char tbuf[320];
    std::snprintf(tbuf, sizeof(tbuf), "fatal.std_terminate what=%s guest_lr=0x%08X",
                  what, guest_lr);
    LogLine(tbuf);
    std::abort();
  });
  LogLine("boot.start build=FH1-Switch-v0.9.5-pass35-60fps-fsr");
  {
    const auto ep = fh1::switch_mem::GetEarlyOwnProcProbe();
    char ebuf[192];
    std::snprintf(ebuf, sizeof(ebuf),
                  "gm.own_proc.early ran=%d from_env=%d handle=0x%X "
                  "create_rc=0x%08X thr_rc=0x%08X send_rc=0x%08X recv_rc=0x%08X",
                  ep.ran ? 1 : 0, ep.from_env ? 1 : 0,
                  static_cast<unsigned>(ep.handle),
                  static_cast<unsigned>(ep.create_rc),
                  static_cast<unsigned>(ep.thread_rc),
                  static_cast<unsigned>(ep.send_rc),
                  static_cast<unsigned>(ep.recv_rc));
    LogLine(ebuf);
  }

  // Mount bundled RomFS when launched as an installed NSP (monolithic or
  // FAT32 2-NSP split Base + AddOnContent DLC). RAII guard unmounts cleanly.
  static constexpr u64 kAocDataPackTitleId = 0x0100F41000009001ULL;
  struct RomfsGuard {
    bool ok = false;
    bool romfs2_ok = false;
    Result rc = 0;
    Result rc2 = 0;
    int romfs2_sid = -1;
    RomfsGuard() {
      rc = romfsInit();
      ok = R_SUCCEEDED(rc);
    }
    bool MountAocDataPack() {
      static constexpr NcmStorageId kStorageIds[] = {
          NcmStorageId_None,
          NcmStorageId_Any,
          NcmStorageId_SdCard,
          NcmStorageId_BuiltInUser,
          NcmStorageId_GameCard,
      };
      for (NcmStorageId sid : kStorageIds) {
        Result r = romfsMountFromDataArchive(kAocDataPackTitleId, sid, "romfs2");
        rc2 = r;
        if (R_SUCCEEDED(r)) {
          romfs2_ok = true;
          romfs2_sid = static_cast<int>(sid);
          fh1::switch_platform::SetRomfs2Mounted(true);
          return true;
        }
      }
      return false;
    }
    ~RomfsGuard() {
      if (romfs2_ok) {
        fh1::switch_platform::SetRomfs2Mounted(false);
        romfsUnmount("romfs2");
      }
      if (ok) romfsExit();
    }
  } romfs_guard;

  std::error_code rom_ec;
  const bool has_romfs_game =
      romfs_guard.ok && std::filesystem::is_regular_file("romfs:/game_root/default.xex", rom_ec);
  bool has_romfs2_cars = false;
  if (has_romfs_game) {
    std::error_code cars_ec;
    const bool has_local_cars =
        std::filesystem::is_directory("romfs:/game_root/media/cars", cars_ec);
    if (!has_local_cars) {
      if (romfs_guard.MountAocDataPack()) {
        std::error_code cars2_ec;
        has_romfs2_cars =
            std::filesystem::is_directory("romfs2:/game_root/media/cars", cars2_ec);
      }
      char aoc_buf[220];
      std::snprintf(aoc_buf, sizeof(aoc_buf),
                    "boot.romfs2 tid=%016llX ok=%d sid=%d rc=0x%08X cars=%d",
                    static_cast<unsigned long long>(kAocDataPackTitleId),
                    romfs_guard.romfs2_ok ? 1 : 0, romfs_guard.romfs2_sid,
                    static_cast<unsigned>(romfs_guard.rc2),
                    has_romfs2_cars ? 1 : 0);
      LogLine(aoc_buf);
    }
  }
  {
    char rbuf[192];
    std::snprintf(rbuf, sizeof(rbuf),
                  "boot.romfs env_nso=%d romfs_ok=%d rc=0x%08X romfs_game=%d romfs2=%d",
                  envIsNso() ? 1 : 0, romfs_guard.ok ? 1 : 0,
                  static_cast<unsigned>(romfs_guard.rc), has_romfs_game ? 1 : 0,
                  romfs_guard.romfs2_ok ? 1 : 0);
    LogLine(rbuf);
  }

  const bool is_docked = (appletGetOperationMode() == AppletOperationMode_Console);
  SwitchConfig cfg;
  if (has_romfs_game) {
    // Monolithic NSP mode: default to bundled romfs:/game_root + romfs:/fh1_switch.cfg
    // so stale pre-Pass-31 SD card files never sabotage the installed NSP, while
    // keeping saves/logs/cache on sdmc:/switch/fh1/ and honoring optional fh1_user.cfg!
    cfg.game_root = "romfs:/game_root";
    LoadSwitchConfigFile("romfs:/fh1_switch.cfg", cfg);
    LoadSwitchConfigFile("sdmc:/switch/fh1/fh1_user.cfg", cfg);
  } else {
    LoadSwitchConfigFile("sdmc:/switch/fh1/fh1_switch.cfg", cfg);
  }
  ApplyPresetDefaults(cfg, is_docked);

  // Immediately present the '由 ArakiW 敬献' 1280x720 boot splash via libnx
  // linear Framebuffer so the display lights up within ~20 ms of launch
  // (skipped only when offscreen_present=1 for headless emulator QA).
  if (!cfg.offscreen_present) {
    bool splash_from_sd = false;
    const bool splash_ok = fh1::switch_platform::ShowEarlyBootSplash(&splash_from_sd);
    char sbuf[128];
    std::snprintf(sbuf, sizeof(sbuf), "boot.splash.early ok=%d src=%s size=1280x720",
                  splash_ok ? 1 : 0,
                  splash_from_sd ? (envIsNso() ? "romfs/sdmc" : "sdmc") : "embedded");
    LogLine(sbuf);
  }

  bool apm_ok = false;
  auto apply_gpu_boost_profile = [&](const char* reason, bool docked_now) {
    if (!apm_ok || !cfg.gpu_boost) return;
    // Official Horizon OS Switch performance profiles (no custom OC required):
    //   Handheld (Normal):
    //     0x92220007 = 1020 MHz CPU / 460.8 MHz GPU / 1600 MHz EMC (on charger / Mariko)
    //     0x92220008 = 1020 MHz CPU / 460.8 MHz GPU / 1331 MHz EMC (handheld boost)
    //     0x00020004 = 1020 MHz CPU / 384.0 MHz GPU / 1331 MHz EMC (fallback)
    //   Docked (Boost):
    //     0x00020004 = 1020 MHz CPU / 768.0 MHz GPU / 1600 MHz EMC
    static constexpr u32 kHandheldProfiles[3] = {0x92220007u, 0x92220008u, 0x00020004u};
    u32 chosen_norm = 0x00020004u;
    Result rc_norm = MAKERESULT(Module_Libnx, LibnxError_NotFound);
    for (u32 prof : kHandheldProfiles) {
      rc_norm = apmSetPerformanceConfiguration(ApmPerformanceMode_Normal, prof);
      if (R_SUCCEEDED(rc_norm)) {
        chosen_norm = prof;
        break;
      }
    }
    const Result rc_boost =
        apmSetPerformanceConfiguration(ApmPerformanceMode_Boost, 0x00020004u);
    u32 active_norm = 0, active_boost = 0;
    apmGetPerformanceConfiguration(ApmPerformanceMode_Normal, &active_norm);
    apmGetPerformanceConfiguration(ApmPerformanceMode_Boost, &active_boost);
    int charger_type = -1;
    if (R_SUCCEEDED(psmInitialize())) {
      PsmChargerType ct = PsmChargerType_Unconnected;
      if (R_SUCCEEDED(psmGetChargerType(&ct))) {
        charger_type = static_cast<int>(ct);
      }
      psmExit();
    }
    char buf[240];
    std::snprintf(buf, sizeof(buf),
                  "apm.gpu_profile reason=%s mode=%s charger=%d "
                  "req_norm=0x%08X(rc=0x%08X) act_norm=0x%08X "
                  "req_dock=0x00020004(rc=0x%08X) act_dock=0x%08X",
                  reason ? reason : "?",
                  docked_now ? "docked" : "handheld",
                  charger_type,
                  static_cast<unsigned>(chosen_norm),
                  static_cast<unsigned>(rc_norm),
                  static_cast<unsigned>(active_norm),
                  static_cast<unsigned>(rc_boost),
                  static_cast<unsigned>(active_boost));
    LogLine(buf);
  };

  if (cfg.fast_load_boost) {
    appletSetCpuBoostMode(ApmCpuBoostMode_FastLoad);
  }
  if (cfg.gpu_boost && R_SUCCEEDED(apmInitialize())) {
    apm_ok = true;
    apply_gpu_boost_profile("boot", is_docked);
  }

  // Initialize libnx BSD sockets (bsd:u) so Xbox 360 DirectPlay/XNet socket
  // probes (e.g. DNET SPDT::Initialize NetDll_socket(AF_INET, SOCK_DGRAM, 0))
  // succeed cleanly on physical Switch hardware.
  struct SocketInitGuard {
    bool ok = false;
    SocketInitGuard() {
      const Result rc = socketInitializeDefault();
      ok = R_SUCCEEDED(rc);
      char sbuf[96];
      std::snprintf(sbuf, sizeof(sbuf), "net.socket_init ok=%d rc=0x%08X",
                    ok ? 1 : 0, static_cast<unsigned>(rc));
      LogLine(sbuf);
    }
    ~SocketInitGuard() {
      if (ok) socketExit();
    }
  } socket_guard;

  const Handle own_proc = static_cast<Handle>(fh1::switch_mem::AcquireOwnProcessHandle());
  {
    char buf[448];
    std::snprintf(buf, sizeof(buf),
                  "env.check own_proc_handle=0x%X title_takeover=%s nso=%d preset=%s "
                  "gpu_backend=%s fps_limit=%d scene=%s fsr=%d(%.2f) shadows=%d fxaa=%d "
                  "aniso=%d mtex=%d lod=%.2f slod=%.2f scpx=%.1f env=%.4f reverb=%d dubo=%d tc=%d "
                  "sbl=%d svel=%d rec_thread=%d vsync=%d game_root=%s",
                  static_cast<unsigned>(own_proc),
                  own_proc ? "YES" : "NO",
                  envIsNso() ? 1 : 0,
                  cfg.preset.c_str(),
                  cfg.gpu_backend.c_str(),
                  cfg.render_fps_limit,
                  cfg.scene_size.empty() ? "1280x720" : cfg.scene_size.c_str(),
                  cfg.fsr ? 1 : 0,
                  cfg.fsr_sharpness,
                  cfg.shadows ? 1 : 0,
                  cfg.fxaa ? 1 : 0,
                  cfg.max_anisotropy,
                  cfg.max_tex_size,
                  cfg.lod_distance_scale,
                  cfg.secondary_lod_scale,
                  cfg.small_cull_px,
                  cfg.env_map_rate,
                  cfg.fmod_reverb ? 1 : 0,
                  cfg.direct_ubo ? 1 : 0,
                  cfg.tiled_cache ? 1 : 0,
                  cfg.skip_dead_bloom ? 1 : 0,
                  cfg.skip_dead_velocity ? 1 : 0,
                  cfg.gpu_record_thread ? 1 : 0,
                  cfg.vsync ? 1 : 0,
                  cfg.game_root.c_str());
    LogLine(buf);
  }
  {
    u64 mem_tot = 0, mem_used = 0, alias_sz = 0, aslr_sz = 0, heap_sz = 0;
    u64 sys_tot = 0, sys_used = 0;
    svcGetInfo(&mem_tot,  InfoType_TotalMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&mem_used, InfoType_UsedMemorySize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&alias_sz, InfoType_AliasRegionSize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&aslr_sz,  InfoType_AslrRegionSize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&heap_sz,  InfoType_HeapRegionSize, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&sys_tot,  InfoType_SystemResourceSizeTotal, CUR_PROCESS_HANDLE, 0);
    svcGetInfo(&sys_used, InfoType_SystemResourceSizeUsed, CUR_PROCESS_HANDLE, 0);
    char mbuf[256];
    std::snprintf(mbuf, sizeof(mbuf),
                  "env.mem total_mb=%llu used_mb=%llu alias_mb=%llu aslr_gb=%llu "
                  "heap_mb=%llu sysres_kb=%llu/%llu",
                  static_cast<unsigned long long>(mem_tot >> 20),
                  static_cast<unsigned long long>(mem_used >> 20),
                  static_cast<unsigned long long>(alias_sz >> 20),
                  static_cast<unsigned long long>(aslr_sz >> 30),
                  static_cast<unsigned long long>(heap_sz >> 20),
                  static_cast<unsigned long long>(sys_used >> 10),
                  static_cast<unsigned long long>(sys_tot >> 10));
    LogLine(mbuf);
  }

  // Register statically-linked SpeechFacade and XMediaFacade modules before Runtime::Setup.
  fh1::switch_platform::RegisterStaticRecompiledModule(
      "pinyon_shift_SpeechFacade_default",
      reinterpret_cast<void*>(&ReXModule_Register_speech),
      reinterpret_cast<void*>(&ReXModule_GetImageInfo_speech));
  fh1::switch_platform::RegisterStaticRecompiledModule(
      "pinyon_shift_XMediaFacade_default",
      reinterpret_cast<void*>(&ReXModule_Register_xmedia),
      reinterpret_cast<void*>(&ReXModule_GetImageInfo_xmedia));
  {
    const auto* sp_info = ReXModule_GetImageInfo_speech();
    const auto* xm_info = ReXModule_GetImageInfo_xmedia();
    char sbuf[192];
    std::snprintf(sbuf, sizeof(sbuf),
                  "modules.static_registered speech=0x%08X+0x%X xmedia=0x%08X+0x%X",
                  sp_info ? sp_info->image_base : 0u, sp_info ? sp_info->image_size : 0u,
                  xm_info ? xm_info->image_base : 0u, xm_info ? xm_info->image_size : 0u);
    LogLine(sbuf);
  }

  // Apply Switch Tegra X1 60 FPS performance & compatibility CVars.
  rex::cvar::SetFlagByName("gpu_backend", cfg.gpu_backend);
  rex::cvar::SetFlagByName("vsync", cfg.vsync ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_fxaa", cfg.fxaa ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_fsr", cfg.fsr ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_fsr_sharpness", std::to_string(cfg.fsr_sharpness));
  rex::cvar::SetFlagByName("deko3d_max_anisotropy", std::to_string(cfg.max_anisotropy));
  rex::cvar::SetFlagByName("deko3d_max_tex_size", std::to_string(cfg.max_tex_size));
  rex::cvar::SetFlagByName("deko3d_direct_ubo", cfg.direct_ubo ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_tiled_cache", cfg.tiled_cache ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_skip_dead_bloom", cfg.skip_dead_bloom ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_skip_dead_velocity", cfg.skip_dead_velocity ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_offscreen_present", cfg.offscreen_present ? "true" : "false");
  rex::cvar::SetFlagByName("deko3d_dump_frame_ppm", cfg.dump_frame_ppm ? "true" : "false");
  rex::cvar::SetFlagByName("switch_autotest_input", cfg.autotest_input ? "true" : "false");
  fh1::switch_mem::SetEagerMirrorMapping(cfg.eager_mirror_map);
  rex::cvar::SetFlagByName("host_present_fps_limit", "0");
  rex::cvar::SetFlagByName("gpu_record_thread", cfg.gpu_record_thread ? "true" : "false");
  // Switch 3-core pacing (Pass 32): tight 20us cooperative sleep avoids 1ms OS
  // Fast Switch 3-core wait policy: avoid long yield spin loops that contend on
  // 3 cores, sleep briefly (20 us), and publish ring read pointer mid-burst so
  // the guest render thread never stalls waiting for ring space or fences.
  rex::cvar::SetFlagByName("wait_reg_mem_yield_us", "0");
  rex::cvar::SetFlagByName("wait_reg_mem_sleep_us", "20");
  rex::cvar::SetFlagByName("gpu_idle_spin_count", "32");
  rex::cvar::SetFlagByName("gpu_read_pointer_publish_dwords", "2048");
  rex::cvar::SetFlagByName("pinyon_shift_render_idle_sleep_us", "20");
  rex::cvar::SetFlagByName("pinyon_shift_gpu_fence_spin_us", "10");
  rex::cvar::SetFlagByName("fh1_untile_predicated_tiling", "true");
  rex::cvar::SetFlagByName("fh1_msaa_single_sample", "true");
  rex::cvar::SetFlagByName("fh1_msaa_2x", "false");
  rex::cvar::SetFlagByName("draw_resolution_scale_x", "1");
  rex::cvar::SetFlagByName("draw_resolution_scale_y", "1");
  rex::cvar::SetFlagByName("disable_bloom", "true");
  rex::cvar::SetFlagByName("disable_motion_blur", "true");
  rex::cvar::SetFlagByName("disable_depth_of_field", "true");
  rex::cvar::SetFlagByName("occlusion_query_enable", "false");
  rex::cvar::SetFlagByName("clear_memory_page_state", "false");

  // Full pinyon-shift v0.9.5 ARM64 native acceleration & 60 FPS pacing CVars!
  rex::cvar::SetFlagByName("pinyon_shift_guest_native", "true");
  rex::cvar::SetFlagByName("pinyon_shift_native_pow", "true");
  rex::cvar::SetFlagByName("pinyon_shift_native_lzx_decoder", "true");
  rex::cvar::SetFlagByName("pinyon_shift_native_audio_output", "true");
  rex::cvar::SetFlagByName("pinyon_shift_fmod_native_parameq", "true");
  rex::cvar::SetFlagByName("pinyon_shift_fmod_reverb", cfg.fmod_reverb ? "true" : "false");
  rex::cvar::SetFlagByName("pinyon_shift_fmod_stereo", cfg.fmod_stereo ? "true" : "false");
  rex::cvar::SetFlagByName("pinyon_shift_native_scene_cull",
                           cfg.native_scene_cull ? "true" : "false");
  rex::cvar::SetFlagByName("pinyon_shift_voice_chat_idle", "true");
  rex::cvar::SetFlagByName("pinyon_shift_loading_screen_minimum", "false");
  rex::cvar::SetFlagByName("pinyon_shift_skip_empty_array_walk", "true");
  rex::cvar::SetFlagByName("pinyon_shift_game_db_indexes", "true");
  rex::cvar::SetFlagByName("pinyon_shift_fh1_source_presentation", "true");
  rex::cvar::SetFlagByName("pinyon_shift_reuse_gamma_ramp", "true");
  rex::cvar::SetFlagByName("pinyon_shift_skip_unchanged_device_gamma", "true");
  rex::cvar::SetFlagByName("pinyon_shift_block_on_gpu_fence", "true");
  rex::cvar::SetFlagByName("pinyon_shift_pause_settings", "false");
  // ARM64 Switch 3-core CPU tuning: avoid Cortex-A57 FPCR pipeline flushes
  // and yield cooperatively on Xbox 360 db16cyc spin-waits.
  rex::cvar::SetFlagByName("ppc_fixed_fp_mode", "true");
  rex::cvar::SetFlagByName("ppc_db16cyc_hint", "2");
  rex::cvar::SetFlagByName("video_mode_refresh_rate", "60.0");
  // Match upstream pinyon_shift_app.cpp:222 (strict XMA packet admission
  // avoids feeding zero-padded frames into FFmpeg XMA2 decoder).
  rex::cvar::SetFlagByName("xma_relaxed_padding_admission", "false");

  rex::cvar::SetFlagByName("pinyon_shift_fh1_render_fps_limit",
                           std::to_string(cfg.render_fps_limit));
  rex::cvar::SetFlagByName("pinyon_shift_fh1_shadows", cfg.shadows ? "true" : "false");
  rex::cvar::SetFlagByName("pinyon_shift_fh1_env_map_rate", std::to_string(cfg.env_map_rate));
  rex::cvar::SetFlagByName("pinyon_shift_lod_distance_scale",
                           std::to_string(cfg.lod_distance_scale));
  rex::cvar::SetFlagByName("pinyon_shift_switch_secondary_lod_scale",
                           std::to_string(cfg.secondary_lod_scale));
  rex::cvar::SetFlagByName("pinyon_shift_switch_small_cull_px",
                           std::to_string(cfg.small_cull_px));
  // DL-2.1 native D3D draw slice + word-checked compiled display lists
  // (gpu_d3d_list_watch=0 because Horizon OS disallows SVC 0x73 on SVC 0x74!).
  rex::cvar::SetFlagByName("pinyon_shift_d3d_slice", std::to_string(cfg.d3d_slice));
  rex::cvar::SetFlagByName("gpu_d3d_list_compile", std::to_string(cfg.d3d_slice));
  rex::cvar::SetFlagByName("gpu_d3d_list_watch", "0");
  rex::cvar::SetFlagByName("gpu_d3d_list_host_regs", "0");
  rex::cvar::SetFlagByName("pinyon_shift_physics_ai_step_interval",
                           std::to_string(cfg.ai_physics_interval));
  rex::cvar::SetFlagByName("pinyon_shift_ui_update_interval",
                           std::to_string(cfg.ui_update_interval));
  rex::cvar::SetFlagByName("pinyon_shift_audio_update_interval",
                           std::to_string(cfg.audio_update_interval));
  if (!cfg.scene_size.empty()) {
    rex::cvar::SetFlagByName("pinyon_shift_fh1_scene_size", cfg.scene_size);
  }
  if (cfg.skip_opening_movies) {
    rex::cvar::SetFlagByName("pinyon_shift_skip_opening_movies", "true");
  }

  // Verify game_root contains default.xex before constructing Runtime.
  const std::filesystem::path xex_path =
      std::filesystem::path(cfg.game_root) / "default.xex";
  {
    std::error_code xex_ec;
    if (!std::filesystem::is_regular_file(xex_path, xex_ec)) {
      pinyon_shift::diagnostics::RecordEvent(
          "boot.error.missing_default_xex",
          {{"expected", xex_path.string()}});
      fh1::switch_platform::CloseEarlyBootSplash();
      appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
      if (apm_ok) apmExit();
      return 2;
    }
  }
  LogLine("boot.verify_xex ok=1");

  rex::RuntimeConfig rt_cfg;
  rt_cfg.graphics = rex::system::LoadGpuPlugin("fh1", cfg.gpu_backend);
  if (!rt_cfg.graphics) {
    LogLine("boot.error.gpu_plugin_failed");
    fh1::switch_platform::CloseEarlyBootSplash();
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    if (apm_ok) apmExit();
    return 3;
  }
  {
    char buf[128];
    std::snprintf(buf, sizeof(buf), "boot.gpu_plugin ok=1 backend=%s", cfg.gpu_backend.c_str());
    LogLine(buf);
  }

  // Horizon OS SVC 0x74 (svcMapProcessMemory) requires a real process handle,
  // which is only granted under Title Takeover (hold R on an installed title)
  // or installed exefs NSP — NOT Applet Mode / bare emulator NRO launch.
  if (own_proc == INVALID_HANDLE && !cfg.allow_no_takeover) {
    LogLine("boot.blocked.title_takeover_required own_proc=0x0 "
            "hint=Launch_via_Title_Takeover_(hold_R_on_installed_title)_for_SVC_0x74");
    rt_cfg.graphics->Shutdown();
    rt_cfg.graphics.reset();
    fh1::switch_platform::CloseEarlyBootSplash();
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    if (apm_ok) apmExit();
    return 10;
  }

  // Horizon OS main-thread UI context + native Switch swkbd XAM provider.
  const std::filesystem::path state_root = pinyon_shift::diagnostics::StateRoot();
  fh1::switch_platform::SwitchAppContext app_context;
  fh1::switch_platform::SwitchXamUiProvider xam_ui_provider;

  // Optional mod loading & save-profile isolation (matches upstream NP-7.3/7.5).
  if (!cfg.enabled_mods.empty()) {
    if (!pinyon_shift::mod::ModsShareSave(state_root, cfg.enabled_mods)) {
      const std::string prof =
          pinyon_shift::mod::RequestedProfile(state_root, cfg.enabled_mods);
      const std::filesystem::path mod_user_root =
          state_root / (prof.empty() ? std::string("user-modded") : ("user-" + prof));
      rex::filesystem::CreateDirectories(mod_user_root);
      cfg.user_root = mod_user_root.string();
      pinyon_shift::mod::SetModdedProfile(mod_user_root);
    }
    pinyon_shift::mod::HostServices mod_services;
    mod_services.post_to_ui = [&app_context](std::function<void()> task) {
      app_context.CallInUIThreadDeferred(std::move(task));
    };
    pinyon_shift::mod::LoadMods(state_root, cfg.enabled_mods, std::move(mod_services));
    char buf[160];
    std::snprintf(buf, sizeof(buf), "mods.loaded count=%zu any=%d",
                  pinyon_shift::mod::Mods().size(),
                  pinyon_shift::mod::AnyModLoaded() ? 1 : 0);
    LogLine(buf);
  }

  // Pre-launch save lifecycle: apply any scheduled restore & quarantine corrupt car cards.
  LogLine("boot.save_prep_enter");
  pinyon_shift::SaveBackups::ApplyPendingRestore(cfg.user_root, state_root / "backups" / "saves");
  const size_t repaired_cards =
      pinyon_shift::save::QuarantineStripedCarCards(cfg.user_root, state_root / "backups" / "car-cards");
  if (repaired_cards > 0) {
    char buf[96];
    std::snprintf(buf, sizeof(buf), "save.car_cards.repaired count=%zu", repaired_cards);
    LogLine(buf);
  }
  LogLine("boot.save_prep_ok");

  // Configure Switch HID input once before Runtime::Setup() & guest threads
  // start so hotkey_pad and SwitchInputDriver share a race-free Npad config.
  padConfigureInput(1, HidNpadStyleSet_NpadStandard | HidNpadStyleTag_NpadGc);
  PadState hotkey_pad{};
  padInitializeDefault(&hotkey_pad);

  rex::Runtime runtime(cfg.game_root, cfg.user_root, {}, cfg.cache_root, {});
  runtime.set_app_context(&app_context);
  rt_cfg.audio_factory = REX_AUDIO_BACKEND(rex::audio::sw::SwitchAudioSystem);
  rt_cfg.input_factory = [](bool tool_mode) {
    auto input = rex::input::CreateDefaultInputSystem(tool_mode);
    if (auto* sys = dynamic_cast<rex::input::InputSystem*>(input.get())) {
      sys->SetDeviceAssignment(std::make_unique<rex::input::SharedAssignment>());
    }
    return input;
  };
  rt_cfg.kernel_init = rex::kernel::InitializeKernel;

  // Release the early Framebuffer right before Runtime::Setup() so deko3d can
  // cleanly attach its DkSwapchain to nwindowGetDefault() and immediately
  // re-present the '由 ArakiW 敬献' splash via hardware DMA during shader load.
  fh1::switch_platform::CloseEarlyBootSplash();
  LogLine("boot.runtime_setup_enter");

  const rex::X_STATUS setup_st = runtime.Setup(PPCImageConfig, std::move(rt_cfg));
  if (setup_st != static_cast<rex::X_STATUS>(0x00000000U)) {
    char buf[128];
    std::snprintf(buf, sizeof(buf),
                  "boot.error.runtime_setup_failed status=0x%08X own_proc=0x%X",
                  static_cast<unsigned>(setup_st), static_cast<unsigned>(own_proc));
    LogLine(buf);
    app_context.QuitFromUIThread();
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    if (apm_ok) apmExit();
    return 4;
  }
  LogLine("runtime.setup_ok");

  // Register recompiled secondary modules (SpeechFacade_default.xex &
  // XMediaFacade_default.xex) with KernelState (mirrors ReXApp::OnInitialize
  // rex_app.cpp:270) so XexLoadImage wires their static function tables!
  if (PPCImageConfig.register_modules && runtime.kernel_state()) {
    PPCImageConfig.register_modules(runtime.kernel_state());
    LogLine("modules.kernel_registered=1");
  }

  // Install native Switch swkbd XAM dialog provider & pre-XEX hooks.
  // NOTE: PinyonShiftInstallRallySeriesLoader & PinyonShiftInstallCarChallengeProbe
  // MUST be installed AFTER LoadXexImage() (matching PinyonShiftApp::OnPreLaunchModule)
  // because they inspect runtime.function_dispatcher()->GetFunction(...).
  rex::kernel::xam::SetXamUiProvider(&xam_ui_provider);
  pinyon_shift::cheats::InstallChangeLog();
  if (runtime.kernel_state() && runtime.kernel_state()->content_manager()) {
    runtime.kernel_state()->content_manager()->SetMarketplaceRoot(cfg.user_root);
  }
  PinyonShiftSetViewportAspectScale(1.0f);
  rex::kernel::xboxkrnl::SetGuestFileOpenObserver(&PinyonShiftObserveGuestFileOpen);
  pinyon_shift::native_renderer::InstallGuestOutputRenderer(runtime.graphics_system());

  // Mount game file overlays (mods, built-in Rally DLC adapter, AudioMix snapshots).
  {
    auto overlays = pinyon_shift::mod::OverlayRoots();
    const bool builtin_rally = PinyonShiftUseBuiltinRallyAdapter();
    if (builtin_rally) {
      overlays.push_back(PinyonShiftRallyAdapterRoot() / "game");
    }
    auto sources = overlays;
    sources.push_back(cfg.game_root);
    if (auto mix = pinyon_shift::audio_mix::Prepare(state_root, sources)) {
      overlays.insert(overlays.begin(), std::move(*mix));
    }
    if (!overlays.empty() && runtime.file_system()) {
      auto overlay = std::make_unique<pinyon_shift::mod::OverlayDevice>(
          "\\Device\\Harddisk0\\Partition1", cfg.game_root, std::move(overlays));
      if (overlay->Initialize() && runtime.file_system()->ReplaceDevice(std::move(overlay))) {
        LogLine(builtin_rally ? "dlc.rally.overlay_mounted" : "mod.overlay.mounted");
      } else {
        LogLine("mod.overlay.error");
      }
    }
  }

  // Start automatic background save backup snapshots (protects saves against crashes).
  std::unique_ptr<pinyon_shift::SaveBackups> save_backups;
  if (cfg.save_backups) {
    save_backups = std::make_unique<pinyon_shift::SaveBackups>(
        cfg.user_root, state_root / "backups" / "saves", /*keep=*/5);
    save_backups->Start();
    LogLine("save.backups.started keep=5");
  }
  LogLine("hooks.pinyon_shift_installed xam_swkbd=1");
  LogLine("boot.load_xex_enter");

  const rex::X_STATUS load_st = runtime.LoadXexImage("game:\\default.xex");
  if (load_st != static_cast<rex::X_STATUS>(0x00000000U)) {
    char buf[128];
    std::snprintf(buf, sizeof(buf),
                  "boot.error.load_xex_failed status=0x%08X",
                  static_cast<unsigned>(load_st));
    LogLine(buf);
    if (save_backups) save_backups->Stop();
    app_context.QuitFromUIThread();
    rex::kernel::xam::SetXamUiProvider(nullptr);
    pinyon_shift::native_renderer::UninstallGuestOutputRenderer(runtime.graphics_system());
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    if (apm_ok) apmExit();
    return 5;
  }
  LogLine("xex.loaded default.xex");
  pinyon_shift::guest_native::RetireGuestCode(runtime.memory());
  fh1::switch_platform::SaveVfsIndexCache();

  // Install post-XEX runtime hooks (function table is now populated!).
  pinyon_shift::mod::NotifyModuleLaunched();
  if (runtime.function_dispatcher()) {
    PinyonShiftInstallRallySeriesLoader(runtime.function_dispatcher());
    PinyonShiftInstallCarChallengeProbe(runtime.function_dispatcher());
  }
  rex::system::AchievementListenerHandle ach_listener = 0;
  if (runtime.kernel_state()) {
    ach_listener = runtime.kernel_state()->achievements().RegisterNotificationCallback(
        [](const rex::system::AchievementEvent& ev) {
          PinyonShiftPlayNotificationSound();
          char buf[192];
          std::snprintf(buf, sizeof(buf),
                        "achievement.unlocked id=%u gamerscore=%u",
                        ev.achievement.id, ev.achievement.gamerscore);
          LogLine(buf);
        });
  }

  pinyon_shift::native_renderer::ApplySceneSize();
  LogLine("boot.launch_module_enter");

  auto module_thread = runtime.LaunchModule();
  if (!module_thread) {
    LogLine("boot.error.launch_module_failed");
    if (ach_listener && runtime.kernel_state()) {
      runtime.kernel_state()->achievements().UnregisterCallback(ach_listener);
    }
    pinyon_shift::mod::NotifyShutdown();
    if (save_backups) save_backups->Stop();
    app_context.QuitFromUIThread();
    rex::kernel::xam::SetXamUiProvider(nullptr);
    pinyon_shift::native_renderer::UninstallGuestOutputRenderer(runtime.graphics_system());
    appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
    if (apm_ok) apmExit();
    return 6;
  }
  LogLine("guest.launched main_thread_running=1");

  // Drop CPU back to normal clocks after boot/load, then IMMEDIATELY re-apply
  // our official GPU boost performance profile (appletSetCpuBoostMode resets
  // APM Normal/Boost configurations when exiting ApmCpuBoostMode_FastLoad!).
  appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
  apply_gpu_boost_profile("post_load", is_docked);

  // Main Horizon OS applet lifecycle loop:
  //   - Pumps SwitchAppContext UI tasks (native swkbd XamShowKeyboardUI),
  //   - Re-applies official GPU performance profiles after Sleep/Wake or HOME return,
  //   - Monitors dock/undock state,
  //   - Handles live mid-game L + R + D-Pad performance/visual hotkeys:
  //       L+R+Up    -> Cycle FPS cap (60 -> 40 -> 30 -> 60)
  //       L+R+Down  -> Toggle daytime shadows (on/off)
  //       L+R+Left  -> Toggle in-game HUD visibility
  //       L+R+Right -> Toggle single-pass FXAA 3.11 (on/off)
  AppletHookState hook_state{};
  hook_state.app_ctx = &app_context;
  hook_state.apm_ok = apm_ok;
  hook_state.gpu_boost = cfg.gpu_boost;
  AppletHookCookie applet_hook_cookie{};
  appletHook(&applet_hook_cookie, &OnSwitchAppletHook, &hook_state);

  int live_fps = cfg.render_fps_limit;
  bool live_shadows = cfg.shadows;
  bool live_fxaa = cfg.fxaa;
  bool live_fsr = cfg.fsr;
  bool last_docked = is_docked;

  while (appletMainLoop() && !app_context.quit_requested()) {
    app_context.ExecutePendingFunctionsFromUIThread();

    if (hook_state.reboost_pending.exchange(false, std::memory_order_acq_rel)) {
      apply_gpu_boost_profile("resume", appletGetOperationMode() == AppletOperationMode_Console);
    }

    const bool cur_docked = (appletGetOperationMode() == AppletOperationMode_Console);
    if (cur_docked != last_docked) {
      last_docked = cur_docked;
      LogLine(cur_docked ? "applet.mode_changed mode=docked"
                         : "applet.mode_changed mode=handheld");
      apply_gpu_boost_profile("mode_change", cur_docked);
      if (cfg.auto_preset && !cfg.has_lod_scale) {
        const char* lod_str = cur_docked ? "5.0" : "6.0";
        rex::cvar::SetFlagByName("pinyon_shift_lod_distance_scale", lod_str);
        LogLine(cur_docked ? "applet.auto_lod scale=5.0" : "applet.auto_lod scale=6.0");
      }
      if (cfg.auto_preset && !cfg.has_sec_lod_scale) {
        const char* slod_str = cur_docked ? "3.5" : "4.0";
        rex::cvar::SetFlagByName("pinyon_shift_switch_secondary_lod_scale", slod_str);
        LogLine(cur_docked ? "applet.auto_slod scale=3.5" : "applet.auto_slod scale=4.0");
      }
      if (cfg.auto_preset && !cfg.has_small_cull_px) {
        const char* scpx_str = cur_docked ? "20.0" : "28.0";
        rex::cvar::SetFlagByName("pinyon_shift_switch_small_cull_px", scpx_str);
        LogLine(cur_docked ? "applet.auto_scpx px=20.0" : "applet.auto_scpx px=28.0");
      }
      if (cfg.auto_preset && !cfg.has_aniso) {
        const char* aniso_str = cur_docked ? "4" : "2";
        rex::cvar::SetFlagByName("deko3d_max_anisotropy", aniso_str);
        LogLine(cur_docked ? "applet.auto_aniso max=4" : "applet.auto_aniso max=2");
      }
      if (cfg.auto_preset && !cfg.has_max_tex_size) {
        rex::cvar::SetFlagByName("deko3d_max_tex_size", "0");
        LogLine("applet.auto_mtex max=0");
      }
    }

    padUpdate(&hotkey_pad);
    const u64 held = padGetButtons(&hotkey_pad);
    const u64 down = padGetButtonsDown(&hotkey_pad);
    if ((held & HidNpadButton_L) && (held & HidNpadButton_R) && down) {
      if (down & HidNpadButton_Up) {
        live_fps = (live_fps >= 60) ? 40 : ((live_fps >= 40) ? 30 : 60);
        rex::cvar::SetFlagByName("pinyon_shift_fh1_render_fps_limit", std::to_string(live_fps));
        char buf[64];
        std::snprintf(buf, sizeof(buf), "hotkey.fps_limit fps=%d", live_fps);
        LogLine(buf);
      } else if (down & HidNpadButton_Down) {
        live_shadows = !live_shadows;
        rex::cvar::SetFlagByName("pinyon_shift_fh1_shadows", live_shadows ? "true" : "false");
        LogLine(live_shadows ? "hotkey.shadows enabled=1" : "hotkey.shadows enabled=0");
      } else if (down & HidNpadButton_Left) {
        pinyon_shift::hud::Toggle();
        LogLine("hotkey.hud_toggled");
      } else if (down & HidNpadButton_Right) {
        if (!cfg.scene_size.empty()) {
          live_fsr = !live_fsr;
          rex::cvar::SetFlagByName("deko3d_fsr", live_fsr ? "true" : "false");
          LogLine(live_fsr ? "hotkey.fsr enabled=1" : "hotkey.fsr enabled=0");
        } else {
          live_fxaa = !live_fxaa;
          rex::cvar::SetFlagByName("deko3d_fxaa", live_fxaa ? "true" : "false");
          LogLine(live_fxaa ? "hotkey.fxaa enabled=1" : "hotkey.fxaa enabled=0");
        }
      }
    }

    uint64_t wait_100ns = app_context.ConsumePendingNotification() ? 10'000ULL : 160'000ULL;
    const auto st = module_thread->Wait(0, 0, 0, &wait_100ns);
    if (st == static_cast<rex::X_STATUS>(0x00000000U)) {
      LogLine("guest.main_thread_exited");
      break;
    }
  }

  LogLine("shutdown.begin");
  appletUnhook(&applet_hook_cookie);
  if (ach_listener && runtime.kernel_state()) {
    runtime.kernel_state()->achievements().UnregisterCallback(ach_listener);
    ach_listener = 0;
  }
  pinyon_shift::mod::NotifyShutdown();
  if (save_backups) {
    save_backups->Stop();
    save_backups.reset();
  }
  app_context.QuitFromUIThread();
  rex::kernel::xam::SetXamUiProvider(nullptr);
  fh1::switch_platform::SaveVfsIndexCache();
  {
    uint64_t io_hits = 0, io_misses = 0, io_blocks = 0;
    fh1::switch_platform::GetIoBlockCacheStats(&io_hits, &io_misses, &io_blocks);
    char buf[128];
    std::snprintf(buf, sizeof(buf),
                  "io_cache.stats hits=%llu misses=%llu resident_blocks=%llu",
                  static_cast<unsigned long long>(io_hits),
                  static_cast<unsigned long long>(io_misses),
                  static_cast<unsigned long long>(io_blocks));
    LogLine(buf);
  }
  pinyon_shift::native_renderer::UninstallGuestOutputRenderer(runtime.graphics_system());
  appletSetCpuBoostMode(ApmCpuBoostMode_Normal);
  if (apm_ok) apmExit();
  LogLine("shutdown.complete");
  return 0;
}
