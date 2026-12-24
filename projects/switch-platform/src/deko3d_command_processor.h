// SPDX-License-Identifier: BSD-3-Clause
// deko3d_command_processor.h -- High-throughput 60 FPS ShiftGlue
// rex::graphics::GraphicsSystem + rex::graphics::CommandProcessor backed by
// Nintendo Switch deko3d.
//
// 60 FPS & Completeness Architecture:
//   - Parallel PM4 Decoder + GPU Recorder Thread (SupportsRecordThread() == true).
//   - Triple-buffered Swapchain (kNumSwapchainBuffers = 3) + configurable VSync
//     to eliminate 60->30 FPS cliff drops.
//   - Unified 64 MiB XeSharedMemory SSBO (48 MiB persistent static VB cache +
//     2x8 MiB double-buffered dynamic VB slice), bound ONCE per frame.
//   - Dedicated GPU Index Buffer cache with ARM64 NEON 16/32-bit endian swap.
//   - Full register-bank dirty epochs + pipeline state shadow cache (shaders,
//     RTs, viewport, scissor, rasterizer, blend, depth/stencil, UBOs, textures).
//   - Packed float constants via DkpkEntry::float_bitmap[4] & targeted VB staging
//     via DkpkEntry::vertex_fetch_bitmap[3].
//   - Native FH1 screen shadow-mask detection (enables pinyon_shift_fh1_shadows=0)
//     and sub-720p scene-size fullscreen scaling (pinyon_shift_fh1_scene_size).
//   - Built-in Maxwell GS for kRectangleList / kPointList + 3D color/depth resolve.

#pragma once

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>

#include <deko3d.h>

#include <rex/graphics/command_processor.h>
#include <rex/graphics/graphics_system.h>
#include <rex/graphics/pipeline/shader/shader.h>
#include <rex/graphics/util/draw.h>

#include "deko3d_rt_cache.h"
#include "deko3d_shader_abi.h"
#include "deko3d_shader_pack.h"
#include "deko3d_slab_pool.h"
#include "deko3d_texture_cache.h"

namespace fh1::deko3d {

class Deko3dShader final : public rex::graphics::Shader {
 public:
  Deko3dShader(rex::graphics::xenos::ShaderType shader_type, uint64_t ucode_data_hash,
               const uint32_t* ucode_dwords, size_t ucode_dword_count,
               const LoadedDkShader* dk_shader = nullptr);
  ~Deko3dShader() override = default;

  bool has_dksh() const { return dk_shader_ != nullptr && dk_shader_->valid; }
  const LoadedDkShader* dk_shader() const { return dk_shader_; }
  void set_dk_shader(const LoadedDkShader* s) { dk_shader_ = s; }

  const LoadedDkShader* dk_shader_early_z() const { return dk_shader_early_z_; }
  bool early_z_probed() const { return early_z_probed_; }
  void set_dk_shader_early_z(const LoadedDkShader* s) {
    dk_shader_early_z_ = s;
    early_z_probed_ = true;
  }

  const LoadedDkShader* dk_shader_depth_alpha() const { return dk_shader_depth_alpha_; }
  bool depth_alpha_probed() const { return depth_alpha_probed_; }
  void set_dk_shader_depth_alpha(const LoadedDkShader* s) {
    dk_shader_depth_alpha_ = s;
    depth_alpha_probed_ = true;
  }

  const LoadedDkShader* dk_shader_early_z_uns() const { return dk_shader_early_z_uns_; }
  bool early_z_uns_probed() const { return early_z_uns_probed_; }
  void set_dk_shader_early_z_uns(const LoadedDkShader* s) {
    dk_shader_early_z_uns_ = s;
    early_z_uns_probed_ = true;
  }

  const LoadedDkShader* dk_shader_std_uns() const { return dk_shader_std_uns_; }
  bool std_uns_probed() const { return std_uns_probed_; }
  void set_dk_shader_std_uns(const LoadedDkShader* s) {
    dk_shader_std_uns_ = s;
    std_uns_probed_ = true;
  }

 protected:
  Translation* CreateTranslationInstance(uint64_t modification) override;

 private:
  const LoadedDkShader* dk_shader_ = nullptr;
  const LoadedDkShader* dk_shader_early_z_ = nullptr;
  const LoadedDkShader* dk_shader_depth_alpha_ = nullptr;
  const LoadedDkShader* dk_shader_early_z_uns_ = nullptr;
  const LoadedDkShader* dk_shader_std_uns_ = nullptr;
  bool early_z_probed_ = false;
  bool depth_alpha_probed_ = false;
  bool early_z_uns_probed_ = false;
  bool std_uns_probed_ = false;
};

struct Deko3dFrameCounters {
  uint64_t shaders_loaded = 0;
  uint64_t shaders_matched_dkpk = 0;
  uint64_t draws_issued = 0;
  uint64_t draws_recorded_gpu = 0;
  uint64_t copies_issued = 0;
  uint64_t swaps_issued = 0;
  uint64_t static_vb_hits = 0;
  uint64_t dyn_vb_copies = 0;
  uint64_t static_ib_hits = 0;
  uint64_t dyn_ib_swaps = 0;
  uint64_t state_binds_emitted = 0;
  uint64_t state_binds_skipped = 0;
  uint64_t rt_binds_emitted = 0;
  uint64_t rt_binds_skipped = 0;
  uint64_t ubo_uploads_emitted = 0;
  uint64_t ubo_uploads_skipped = 0;
  uint64_t zero_copy_resolves = 0;
  uint64_t band_resolves_stitched = 0;
  uint64_t untile_skipped_draws = 0;
  uint64_t deferred_clears = 0;
  uint64_t small_readbacks_queued = 0;
  uint64_t small_readbacks_completed = 0;
  uint64_t fast_tex_cache_hits = 0;
  uint64_t cmd_overflow_allocs = 0;
  uint64_t early_z_draws = 0;
  uint64_t depth_alpha_draws = 0;
  uint64_t unsigned_ps_draws = 0;
  uint64_t noop_draws_skipped = 0;
  uint64_t untile_resolves_skipped = 0;
  uint64_t resolve_barriers_elided = 0;
  uint64_t shared_depth_alias_hits = 0;
  uint64_t depth_rect_clears_executed = 0;
  uint64_t tile720_color_alias_clears = 0;
  uint64_t vs_fetch_uploads = 0;
  uint64_t ps_fetch_uploads = 0;
  uint64_t vs_float_dirty_skips = 0;
  uint64_t ps_float_dirty_skips = 0;
  uint64_t sys_ubo_uploads = 0;
  uint64_t shader_hash_fast_hits = 0;
};

class Deko3dGraphicsSystem;

class Deko3dCommandProcessor final : public rex::graphics::CommandProcessor {
 public:
  Deko3dCommandProcessor(Deko3dGraphicsSystem* graphics_system,
                         rex::system::KernelState* kernel_state,
                         bool headless);
  ~Deko3dCommandProcessor() override;

  bool is_device_ready() const { return device_ != nullptr; }
  bool is_headless() const { return headless_; }
  Deko3dSlabPool& slab_pool() { return slab_pool_; }
  Deko3dShaderPack& shader_pack() { return shader_pack_; }
  Deko3dTextureCache& texture_cache() { return texture_cache_; }
  Deko3dRtCache& rt_cache() { return rt_cache_; }
  Deko3dFrameCounters counters() const;

  bool last_bound_ps_active() const { return pipe_cache_.ps != nullptr; }
  const DkShader* last_bound_ps_ptr() const { return pipe_cache_.ps; }
  DkPolygonMode last_polygon_mode_front() const { return pipe_cache_.rs.polygonModeFront; }
  DkCompareOp last_stencil_back_compare_op() const { return pipe_cache_.dss.stencilBackCompareOp; }
  uint8_t last_stencil_back_ref() const { return pipe_cache_.stencil_back[1]; }
  static constexpr uint32_t frames_in_flight() { return kFramesInFlight; }
  static constexpr uint32_t swapchain_buffer_count() { return kNumSwapchainBuffers; }
  bool TestExecuteDepthOnlyRectClears(const std::vector<Deko3dRtCache::DepthClearRect>& rects,
                                      float host_depth, uint8_t stencil_mask, uint8_t stencil_ref) {
    EnsureFrameBegun();
    const bool ok = rt_cache_.ExecuteDepthOnlyRectClears(cmdbuf_, *register_file_, rects,
                                                         host_depth, stencil_mask, stencil_ref);
    if (ok) {
      pipe_cache_.sc_valid = false;
      pipe_cache_.pipe_memo_valid = false;
    }
    return ok;
  }
  uint32_t last_sys_flags() const { return pipe_cache_.sys_sc.flags; }
  float last_sys_alpha_ref() const { return pipe_cache_.sys_sc.alpha_test_reference; }
  const DkShader* last_bound_gs() const { return pipe_cache_.gs; }
  uint32_t swap_blit_params_size() const;
  bool TestScanCmdBufWords(const uint32_t* needles, uint32_t count,
                           uint32_t* out_found_mask) const;
  bool TestScanLastBlitCmdBufWords(const uint32_t* needles, uint32_t count,
                                   uint32_t* out_found_mask) const;
  void TestSetDisableBloom(int8_t override_val) { test_disable_bloom_override_ = override_val; }
  void TestSetDisableMotionBlur(int8_t override_val) {
    test_disable_motion_blur_override_ = override_val;
  }
  bool bloom_skip_armed() const { return bloom_skip_armed_; }
  void TestArmBloomSkip(bool armed) {
    bloom_skip_armed_ = armed;
    bloom_skip_draws_cur_ = 0u;
  }
  uint64_t bloom_draws_skipped() const { return bloom_draws_skipped_local_; }
  uint64_t bloom_drc_skipped() const { return bloom_drc_skipped_local_; }
  uint64_t velocity_draws_skipped() const { return velocity_draws_skipped_local_; }
  uint64_t swap_fb_miss_count() const { return swap_fb_miss_count_; }
  uint32_t gamma_lut_upload_count() const { return gamma_lut_uploads_; }
  bool last_swap_used_fsr() const { return last_swap_used_fsr_; }
  uint32_t last_swap_active_w() const { return last_swap_active_w_; }
  uint32_t last_swap_active_h() const { return last_swap_active_h_; }
  bool has_fsr_easu_targets() const {
    return fsr_easu_allocs_[0].valid() && fsr_easu_desc_ids_[0] != UINT32_MAX;
  }
  uint32_t gamma_lut_white_frames() const { return gamma_lut_white_frames_; }
  uint8_t gamma_lut_min_rgb() const { return gamma_lut_min_rgb_; }
  uint8_t gamma_lut_max_rgb() const { return gamma_lut_max_rgb_; }
  bool TestStageVertexBuffers(uint32_t* fetch_dwords_48x4,
                              const uint32_t vertex_fetch_bitmap[3]) {
    EnsureFrameBegun();
    return StageSharedVertexBuffers(fetch_dwords_48x4, vertex_fetch_bitmap);
  }

  void BindBuiltinTestShaderHash(uint8_t stage, uint64_t ucode_hash);
  bool TestBindVertexShaderByHash(uint64_t ucode_hash) {
    static const uint32_t kStubWords[4] = {0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u};
    auto* sh = LoadShaderHashed(rex::graphics::xenos::ShaderType::kVertex, 0, kStubWords, 4, ucode_hash);
    if (!sh) return false;
    active_vertex_shader_ = sh;
    return static_cast<Deko3dShader*>(sh)->has_dksh();
  }
  bool TestBindPixelShaderByHash(uint64_t ucode_hash) {
    static const uint32_t kStubWords[4] = {0xAAAAAAAAu, 0xBBBBBBBBu, 0xCCCCCCCCu, 0xDDDDDDDDu};
    auto* sh = LoadShaderHashed(rex::graphics::xenos::ShaderType::kPixel, 0, kStubWords, 4, ucode_hash);
    if (!sh) return false;
    active_pixel_shader_ = sh;
    return static_cast<Deko3dShader*>(sh)->has_dksh();
  }
  void SetTestPhysicalMemory(uint8_t* base, uint32_t size) {
    test_phys_base_ = base;
    test_phys_size_ = size;
    texture_cache_.SetTestPhysicalMemory(base, size);
  }
  DkResHandle TestRequestTextureHandle(
      const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch,
      const DkpkSamplerBinding& binding) {
    EnsureFrameBegun();
    return texture_cache_.RequestCombinedHandle(cmdbuf_, fetch, binding);
  }
  bool InitializeStandaloneForTest();
  void ShutdownStandaloneForTest();

  // Standalone test helper: finalizes the current recording frame without
  // submitting to the hardware queue (used to benchmark CPU command recording
  // and state/VB/IB cache hit rates cleanly on emulators as well as hardware).
  void ResetFrameForBenchmark();

  bool ReadbackPresentedPixel(uint32_t x, uint32_t y, uint8_t rgba_out[4]);
  bool ReadbackImagePixel(const DkImage* img, uint32_t x, uint32_t y, uint8_t rgba_out[4]);
  bool ReadbackImage3DPixel(const DkImage* img, uint32_t x, uint32_t y, uint32_t z,
                            uint8_t rgba_out[4]);
  bool IsQueueInErrorState() const { return queue_ ? dkQueueIsInErrorState(queue_) : true; }
  uint32_t DebugCallbackErrorCount() const;
  uint32_t BlendStatesPatchedCount() const;
  bool TestVerifyBlendHook(uint32_t out_patched_dst_a[3], bool* out_sep_alpha_ok);
  uint64_t TestHashShaderMicrocode(const uint32_t* host_address, uint32_t dword_count) const {
    return HashShaderMicrocode(host_address, dword_count);
  }
  uint64_t shader_hash_fast_hits() const {
    return shader_hash_fast_hits_.load(std::memory_order_relaxed);
  }
  static uint64_t TestFastBufferFingerprint(const uint8_t* data, uint32_t size);
  bool TestVerifyPrimRestartNormalize(bool* out_32_ok, bool* out_16_ok);
  void TestWriteRegistersHostFast(uint32_t start_index, const uint32_t* values,
                                  uint32_t num_registers) {
    WriteRegistersHost(start_index, values, num_registers);
  }
  void TestWriteRegisterSingle(uint32_t index, uint32_t value) {
    WriteRegister(index, value);
  }
  bool TestGammaRampWritten() const {
    std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
    return gamma_ramp_written_ && gamma_ramp_is_pwl_;
  }
  void TestResetGammaRampState() {
    std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
    gamma_ramp_written_ = false;
    gamma_ramp_is_pwl_ = false;
    gamma_lut_dirty_ = true;
  }
  void TestFlushPendingUploadBarrier() {
    EnsureFrameBegun();
    texture_cache_.FlushPendingUploadBarrier(cmdbuf_);
  }
  uint64_t vs_float_epoch() const { return vs_float_epoch_; }
  uint64_t ps_float_epoch() const { return ps_float_epoch_; }
  uint32_t last_vs_fetch_push_offset() const { return last_vs_fetch_push_off_; }
  uint32_t last_vs_fetch_push_size() const { return last_vs_fetch_push_sz_; }
  uint32_t last_ps_fetch_push_offset() const { return last_ps_fetch_push_off_; }
  uint32_t last_ps_fetch_push_size() const { return last_ps_fetch_push_sz_; }
  uint32_t last_ps_fetch_patched_dw3() const { return last_ps_fetch_patched_dw3_; }
  uint64_t last_ps_fetch_exp_sig() const { return last_ps_fetch_exp_sig_; }
  bool has_gpu_timestamp_mem() const { return ts_mem_ != nullptr && ts_cpu_ != nullptr; }
  bool TestClearColorRt0AndReadback(float r, float g, float b, float a, uint8_t rgba_out[4]);
  void DebugFormatLastDraw(char* out, size_t cap) const;
  void DebugRunRt5Isolation(char* out, size_t cap);

  void IssueSwap(uint32_t frontbuffer_ptr, uint32_t frontbuffer_width,
                 uint32_t frontbuffer_height) override;

  void ClearCaches() override;
  void InvalidateGpuMemory() override;

 protected:
  bool SupportsRecordThread() const override { return true; }

  bool SetupContext() override;
  void ShutdownContext() override;

  void WriteRegister(uint32_t index, uint32_t value) override;
  void WriteRegistersFromMem(uint32_t start_index, uint32_t* base,
                             uint32_t num_registers) override;
  void WriteRegistersHost(uint32_t start_index, const uint32_t* values,
                          uint32_t num_registers) override;

  void OnGammaRamp256EntryTableValueWritten() override {
    std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
    gamma_ramp_written_ = true;
    gamma_ramp_is_pwl_ = false;
    gamma_lut_dirty_ = true;
  }
  void OnGammaRampPWLValueWritten() override {
    std::lock_guard<std::recursive_mutex> lock(gamma_lut_mutex_);
    gamma_ramp_written_ = true;
    gamma_ramp_is_pwl_ = true;
    gamma_lut_dirty_ = true;
  }

  uint64_t HashShaderMicrocode(const uint32_t* host_address,
                               uint32_t dword_count) const override;
  rex::graphics::Shader* LoadShader(rex::graphics::xenos::ShaderType shader_type,
                                    uint32_t guest_address,
                                    const uint32_t* host_address,
                                    uint32_t dword_count) override;
  rex::graphics::Shader* LoadShaderHashed(rex::graphics::xenos::ShaderType shader_type,
                                          uint32_t guest_address,
                                          const uint32_t* host_address,
                                          uint32_t dword_count,
                                          uint64_t hash) override;

  bool IssueDraw(rex::graphics::xenos::PrimitiveType prim_type,
                 uint32_t index_count,
                 IndexBufferInfo* index_buffer_info,
                 bool major_mode_explicit) override;
  bool IssueCopy() override;

 private:
  static constexpr uint32_t kFramesInFlight      = 2U;
  static constexpr uint32_t kCmdMemPerFrame      = 4U * 1024U * 1024U;   // 4 MiB x 2 = 8 MiB (+ overflow)
  static constexpr uint32_t kBlitCmdPerFrame     = 64U * 1024U;          // 64 KiB x 2 dedicated SwapBlit cmdbuf
  static constexpr uint32_t kStaticVtxPoolSize   = 96U * 1024U * 1024U;  // 96 MiB static VBs (zero resets!)
  static constexpr uint32_t kDynVtxPerFrame      = 24U * 1024U * 1024U;  // 24 MiB x 2 = 48 MiB
  static constexpr uint32_t kStaticIbPoolSize    = 8U * 1024U * 1024U;   // 8 MiB static IBs
  static constexpr uint32_t kDynIbPerFrame       = 2U * 1024U * 1024U;   // 2 MiB x 2 = 4 MiB
  static constexpr uint32_t kSwapWidth           = 1280U;
  static constexpr uint32_t kSwapHeight          = 720U;
  static constexpr uint32_t kNumSwapchainBuffers = 4U;  // Quad-buffered swapchain + split 3D/Blit submit unlocks 30->60 FPS!

  struct StaticVbEntry {
    uint32_t offset = 0;
    uint64_t fingerprint = 0;
    uint64_t last_checked_frame = 0;
    uint16_t unchanged_checks = 0;
  };
  struct FrameVbEntry {
    uint32_t offset = 0;
    uint64_t fingerprint = 0;
    bool is_static = false;
  };
  struct VbStability {
    uint64_t fingerprint = 0;
    uint32_t stable_frames = 0;
    uint64_t last_seen_frame = 0;
    bool mutated = false;
  };
  struct IbKey {
    uint32_t guest_base = 0;
    uint32_t count = 0;
    uint32_t norm_reset = 0xFFFFFFFFu;  // 0xFFFFFFFFu = no replacement; else guest reset mapped to max
    uint8_t is_32 = 0;
    uint8_t endian = 0;
    uint8_t expand_quads = 0;
    bool operator==(const IbKey& o) const {
      return guest_base == o.guest_base && count == o.count &&
             norm_reset == o.norm_reset && is_32 == o.is_32 &&
             endian == o.endian && expand_quads == o.expand_quads;
    }
  };
  struct IbKeyHash {
    size_t operator()(const IbKey& k) const noexcept {
      uint64_t h = uint64_t(k.guest_base) * 0x9E3779B97F4A7C15ULL;
      h ^= uint64_t(k.norm_reset) * 0xBF58476D1CE4E5B9ULL;
      h ^= (uint64_t(k.count) << 16) | (uint64_t(k.is_32) << 8) |
           (uint64_t(k.endian) << 4) | k.expand_quads;
      return static_cast<size_t>(h ^ (h >> 33));
    }
  };
  struct StaticIbEntry {
    DkGpuAddr gpu_addr = 0;
    uint64_t fingerprint = 0;
    uint64_t last_checked_frame = 0;
    uint16_t unchanged_checks = 0;
  };
  struct FrameIbEntry {
    DkGpuAddr gpu_addr = 0;
    uint64_t fingerprint = 0;
    bool is_static = false;
  };
  static constexpr uint32_t kFrameCacheTableSize = 2048u;
  static constexpr uint32_t kFrameCacheMaxProbe  = 32u;
  static constexpr uint32_t kStaticFastTableSize = 4096u;
  struct FastStaticVbEntry {
    uint32_t gen = 0;
    uint32_t offset = 0;
    uint64_t key = 0;
    uint64_t valid_until_frame = 0;
  };
  struct FastStaticIbEntry {
    uint32_t gen = 0;
    IbKey key{};
    DkGpuAddr gpu_addr = 0;
    uint64_t valid_until_frame = 0;
  };
  struct FrameVbSlot {
    uint32_t gen = 0;
    uint64_t key = 0;
    FrameVbEntry val{};
  };
  struct FrameIbSlot {
    uint32_t gen = 0;
    IbKey key{};
    FrameIbEntry val{};
  };

  struct PipeStateCache {
    bool valid = false;
    const DkShader* vs = nullptr;
    const DkShader* gs = nullptr;
    const DkShader* ps = nullptr;
    bool gs_unbound_known = false;
    bool ps_unbound_known = false;

    bool vp_valid = false;
    DkViewport vp{};
    bool sc_valid = false;
    DkScissor sc{};
    bool rs_valid = false;
    DkRasterizerState rs{};
    bool color_valid = false;
    DkColorState cs{};
    DkColorWriteState cws{};
    DkBlendState bs[4]{};
    float blend_const[4]{};
    bool dss_valid = false;
    DkDepthStencilState dss{};
    bool stencil_valid = false;
    uint8_t stencil_front[3]{};
    uint8_t stencil_back[3]{};
    bool depth_bias_valid = false;
    float depth_bias_const = 0.0f;
    float depth_bias_slope = 0.0f;
    bool prim_restart_valid = false;
    bool prim_restart_enable = false;
    uint32_t prim_restart_index = 0;

    // O(1) pipeline-state + viewport/scissor memoization keyed on
    // CommandProcessor::render_state_epoch_ and draw scalars.
    bool pipe_memo_valid = false;
    uint64_t pipe_memo_render_epoch = 0;
    uint32_t pipe_memo_color_mask = 0;
    uint32_t pipe_memo_depth_ctrl = 0;
    uint32_t pipe_memo_rt_w = 0;
    uint32_t pipe_memo_rt_h = 0;
    uint8_t pipe_memo_flags = 0;
    rex::graphics::draw_util::ViewportInfo cached_vp_info{};

    bool sys_ubo_valid = false;
    Deko3dSystemConstants sys_sc{};
    DkGpuAddr sys_ubo_gpu = 0;
    uint32_t sys_ubo_size = 0;
    bool sys_bound_gs = false;
    bool sys_bound_ps = false;
    uint64_t sys_memo_render_epoch = 0;
    uint32_t sys_memo_sign_tex_mask = 0;
    uint32_t sys_sign_dirty_tf = 0xFFFFFFFFu;
    uint32_t sys_memo_depth_ctrl = 0;
    uint32_t sys_memo_line_loop_cnt = 0;
    uint8_t sys_memo_prim = 0;
    uint8_t sys_memo_flags = 0;

    uint64_t vs_float_epoch = 0;
    const LoadedDkShader* vs_float_shader = nullptr;
    std::array<uint64_t, 4> vs_float_dirty_bits{
        ~0ULL, ~0ULL, ~0ULL, ~0ULL};
    uint64_t ps_float_epoch = 0;
    const LoadedDkShader* ps_float_shader = nullptr;
    std::array<uint64_t, 4> ps_float_dirty_bits{
        ~0ULL, ~0ULL, ~0ULL, ~0ULL};
    uint64_t bl_epoch = 0;
    bool bl_bound_ps = false;

    // Pass 25: Independent VS & PS kUboFetch dirty tracking + trimmed push spans.
    bool vs_fetch_valid = false;
    uint32_t vs_fetch_vfb[3]{};
    uint32_t vs_fetch_tex_mask = 0;
    uint32_t vs_fetch_dirty_vf[3]{0xFFFFFFFFu, 0xFFFFFFFFu, 0xFFFFFFFFu};
    uint32_t vs_fetch_dirty_tf = 0xFFFFFFFFu;
    bool vs_fetch_has_dynamic_vb = false;
    uint64_t vs_fetch_exp_sig = 0;
    uint64_t vs_fetch_exp_epoch = 0;
    bool ps_fetch_valid = false;
    uint32_t ps_fetch_covered_mask = 0;
    uint32_t ps_fetch_dirty_tf = 0xFFFFFFFFu;
    uint64_t ps_fetch_exp_sig = 0;
    uint64_t ps_fetch_exp_epoch = 0;

    // Pass 31: Memoize ArePsTexturesAllUnsigned per (used_tex_mask, dirty_tf, tex_epoch).
    bool ps_uns_valid = false;
    bool ps_uns_result = false;
    uint32_t ps_uns_mask = 0;
    uint32_t ps_uns_dirty_tf = 0xFFFFFFFFu;
    uint64_t ps_uns_tex_epoch = 0;

    bool vs_tex_valid = false;
    const LoadedDkShader* vs_tex_shader = nullptr;
    uint32_t vs_tex_bind_dirty_tf = 0xFFFFFFFFu;
    uint64_t vs_tex_cache_epoch = 0;
    uint32_t vs_tex_count = 0;
    std::array<DkResHandle, kMaxCombinedSamplersPerStage> vs_tex_handles{};
    bool ps_tex_valid = false;
    const LoadedDkShader* ps_tex_shader = nullptr;
    uint32_t ps_tex_bind_dirty_tf = 0xFFFFFFFFu;
    uint64_t ps_tex_cache_epoch = 0;
    uint32_t ps_tex_count = 0;
    std::array<DkResHandle, kMaxCombinedSamplersPerStage> ps_tex_handles{};

    void Invalidate() {
      valid = false;
      vs = gs = ps = nullptr;
      gs_unbound_known = false;
      ps_unbound_known = false;
      vp_valid = sc_valid = rs_valid = color_valid = dss_valid = stencil_valid = false;
      depth_bias_valid = prim_restart_valid = false;
      pipe_memo_valid = false;
      sys_ubo_valid = false;
      sys_bound_gs = sys_bound_ps = false;
      sys_memo_render_epoch = 0;
      sys_memo_sign_tex_mask = 0;
      sys_sign_dirty_tf = 0xFFFFFFFFu;
      vs_float_epoch = ps_float_epoch = bl_epoch = 0;
      vs_float_shader = ps_float_shader = nullptr;
      vs_float_dirty_bits.fill(~0ULL);
      ps_float_dirty_bits.fill(~0ULL);
      bl_bound_ps = false;
      vs_fetch_valid = ps_fetch_valid = vs_fetch_has_dynamic_vb = false;
      vs_fetch_vfb[0] = vs_fetch_vfb[1] = vs_fetch_vfb[2] = 0;
      vs_fetch_tex_mask = 0;
      vs_fetch_dirty_vf[0] = vs_fetch_dirty_vf[1] = vs_fetch_dirty_vf[2] = 0xFFFFFFFFu;
      vs_fetch_dirty_tf = 0xFFFFFFFFu;
      vs_fetch_exp_sig = 0;
      vs_fetch_exp_epoch = 0;
      ps_fetch_covered_mask = 0;
      ps_fetch_dirty_tf = 0xFFFFFFFFu;
      ps_fetch_exp_sig = 0;
      ps_fetch_exp_epoch = 0;
      ps_uns_valid = false;
      ps_uns_result = false;
      ps_uns_mask = 0;
      ps_uns_dirty_tf = 0xFFFFFFFFu;
      ps_uns_tex_epoch = 0;
      vs_tex_valid = ps_tex_valid = false;
      vs_tex_shader = ps_tex_shader = nullptr;
      vs_tex_bind_dirty_tf = ps_tex_bind_dirty_tf = 0xFFFFFFFFu;
      vs_tex_count = ps_tex_count = 0;
    }

    // Minimal invalidation after 3D-engine PerformCopyResolve: preserves VS/PS
    // float UBOs (1,2), bool/loop UBO (3), fetch UBOs (4), VS UBO 0, VS textures,
    // depth_bias, prim_restart, and stencil state (none touched by resolve)!
    void InvalidateAfterResolve() {
      valid = false;
      vs = gs = ps = nullptr;
      gs_unbound_known = false;
      ps_unbound_known = false;
      vp_valid = sc_valid = rs_valid = color_valid = dss_valid = false;
      pipe_memo_valid = false;
      sys_bound_ps = false;
      ps_tex_valid = false;
      ps_tex_shader = nullptr;
      ps_tex_bind_dirty_tf = 0xFFFFFFFFu;
      ps_tex_count = 0;
      ps_uns_valid = false;
      vs_fetch_exp_epoch = 0;
      ps_fetch_exp_epoch = 0;
    }
  };

  void BumpDirtyEpochsForRange(uint32_t start_index, uint32_t num_registers);
  void EnsureFrameBegun();
  void WriteUbo(const UploadAlloc& dst, const void* src, uint32_t payload_bytes,
                uint32_t ubo_bytes);
  void WriteUboSlice(const UploadAlloc& dst, const void* src, uint32_t offset_bytes,
                     uint32_t slice_bytes, uint32_t ubo_bytes);
  void ClearFrameVbCache();
  FrameVbEntry* FindFrameVb(uint64_t key);
  void PutFrameVb(uint64_t key, const FrameVbEntry& val);
  void ClearFrameIbCache();
  FrameIbEntry* FindFrameIb(const IbKey& key);
  void PutFrameIb(const IbKey& key, const FrameIbEntry& val);
  void SyncPerfAtomics() const;
  void PopulateSystemConstants(Deko3dSystemConstants& sc,
                               rex::graphics::xenos::PrimitiveType prim_type,
                               uint32_t index_count,
                               const rex::graphics::draw_util::ViewportInfo& vp_info,
                               bool primitive_polygonal,
                               uint32_t used_texture_mask) const;
  bool StageSharedVertexBuffers(uint32_t* fetch_dwords_48x4,
                                const uint32_t vertex_fetch_bitmap[3],
                                bool* out_any_dynamic = nullptr,
                                bool* out_any_restaged = nullptr,
                                uint32_t* out_rewritten_tex_mask = nullptr);
  DkGpuAddr StageIndexBuffer(const IndexBufferInfo& ib_info, uint32_t index_count,
                             bool expand_quads, bool normalize_reset,
                             uint32_t guest_reset_index,
                             DkIdxFormat* out_fmt, uint32_t* out_count);
  void UploadPackedFloatConstants(DkStage stage, uint32_t ubo_slot,
                                  uint32_t base_reg_index,
                                  const DkpkEntry& entry);
  void BindPipelineStates(const rex::graphics::draw_util::ViewportInfo& vp_info,
                          const rex::graphics::draw_util::Scissor& scissor,
                          rex::graphics::reg::RB_DEPTHCONTROL depth_ctrl,
                          uint32_t normalized_color_mask,
                          bool primitive_polygonal,
                          bool disable_cull,
                          float vp_untile_dx = 0.0f,
                          float vp_untile_dy = 0.0f);

  static void OnCmdBufAddMem(void* user_data, DkCmdBuf cmdbuf, size_t min_req_size);
  void FreeOverflowCmdMemSlot(uint32_t slot);

  Deko3dGraphicsSystem* deko_gs_ = nullptr;
  bool headless_ = true;
  uint8_t* test_phys_base_ = nullptr;
  uint32_t test_phys_size_ = 0;

  DkDevice device_{};
  DkQueue queue_{};
  DkMemBlock cmd_mem_{};
  DkCmdBuf cmdbuf_{};
  DkMemBlock blit_cmd_mem_{};
  DkCmdBuf blit_cmdbuf_{};
  // Pass 25/26: Hardware Maxwell GPU timestamp buffer (4 KiB):
  //   [0..95]    : 3 in-flight frame slots x (start + end, 16 B each)
  //   [256..351] : 1-shot per-phase profiler (6 x 16 B markers: pre/main/res/post/ui)
  static constexpr uint32_t kGpuProfTsOffset = 256u;
  DkMemBlock ts_mem_{};
  uint8_t* ts_cpu_ = nullptr;
  DkGpuAddr ts_gpu_ = 0;
  std::array<bool, kFramesInFlight> ts_slot_recorded_{};
  bool prof_active_this_frame_ = false;
  bool prof_daytime_done_ = false;
  uint32_t prof_slot_mask_ = 0;
  int32_t prof_pending_slot_ = -1;
  uint64_t prof_pending_frame_ = 0;
  uint32_t prof_draws_main_ = 0;
  uint32_t prof_draws_post_ = 0;
  uint32_t prof_draws_total_ = 0;
  uint32_t cmd_per_frame_ = 0;
  std::array<std::vector<DkMemBlock>, kFramesInFlight> overflow_cmd_mems_{};
  bool frame_recording_ = false;
  uint32_t frame_slot_ = 0;
  uint64_t frame_number_ = 1;
  std::array<DkFence, kFramesInFlight> frame_fences_{};
  std::array<bool, kFramesInFlight> frame_fence_pending_{};

  // Unified GPU XeSharedMemory SSBO: [0 .. static_vtx_size_) persistent static
  // VBs + [static_vtx_size_ + slot*dyn_vtx_per_frame_, ...) per-frame dynamic.
  DkMemBlock vtx_mem_{};
  uint8_t* vtx_cpu_ = nullptr;
  DkGpuAddr vtx_gpu_ = 0;
  uint32_t vtx_total_size_ = 0;
  uint32_t static_vtx_size_ = 0;
  uint32_t static_vtx_cursor_ = 0;
  uint32_t dyn_vtx_per_frame_ = 0;
  uint32_t dyn_vtx_slice_off_ = 0;
  uint32_t dyn_vtx_cursor_ = 0;
  bool static_vtx_reset_pending_ = false;
  std::array<FrameVbSlot, kFrameCacheTableSize> frame_vb_table_{};
  uint32_t frame_vb_gen_ = 1;
  uint32_t frame_vb_count_ = 0;
  std::array<FastStaticVbEntry, kStaticFastTableSize> fast_static_vb_{};
  uint32_t static_vb_fast_gen_ = 1;
  std::unordered_map<uint64_t, StaticVbEntry> static_vb_cache_;
  std::unordered_map<uint64_t, VbStability> vb_stability_;

  // Dedicated GPU Index Buffer pool: static IB cache + double-buffered dynamic slice.
  DkMemBlock ib_mem_{};
  uint8_t* ib_cpu_ = nullptr;
  DkGpuAddr ib_gpu_ = 0;
  uint32_t static_ib_size_ = 0;
  uint32_t static_ib_cursor_ = 0;
  uint32_t dyn_ib_per_frame_ = 0;
  uint32_t dyn_ib_slice_off_ = 0;
  uint32_t dyn_ib_cursor_ = 0;
  bool static_ib_reset_pending_ = false;
  std::array<FrameIbSlot, kFrameCacheTableSize> frame_ib_table_{};
  uint32_t frame_ib_gen_ = 1;
  uint32_t frame_ib_count_ = 0;
  std::array<FastStaticIbEntry, kStaticFastTableSize> fast_static_ib_{};
  uint32_t static_ib_fast_gen_ = 1;
  std::unordered_map<IbKey, StaticIbEntry, IbKeyHash> static_ib_cache_;
  std::unordered_map<IbKey, VbStability, IbKeyHash> ib_stability_;

  // Register-bank dirty epochs (shader/fetch constants; render-state changes
  // use inherited CommandProcessor::render_state_epoch_ which ignores per-draw
  // registers and unchanged writes!).
  uint64_t vs_float_epoch_ = 1;
  uint64_t ps_float_epoch_ = 1;
  uint64_t fetch_epoch_ = 1;
  uint64_t bool_loop_epoch_ = 1;
  PipeStateCache pipe_cache_{};
  bool direct_ubo_enabled_ = false;
  bool tiled_cache_enabled_ = false;
  bool fxaa_enabled_ = false;
  bool bloom_skip_enabled_ = false;
  bool bloom_skip_armed_ = false;
  int8_t test_disable_bloom_override_ = -1;
  uint32_t bloom_skip_draws_cur_ = 0;
  uint64_t bloom_draws_skipped_local_ = 0;
  uint64_t bloom_drc_skipped_local_ = 0;
  bool bloom_disarm_logged_ = false;
  bool velocity_skip_enabled_ = false;
  bool velocity_resolve_skip_pending_ = false;
  int8_t test_disable_motion_blur_override_ = -1;
  uint64_t velocity_draws_skipped_local_ = 0;
  uint32_t last_blit_slot_ = 0;
  uint32_t last_blit_words_ = 0;
  uint64_t swap_fb_miss_count_ = 0;
  uint64_t dyn_vb_overflow_count_ = 0;
  uint32_t gamma_lut_uploads_ = 0;
  uint32_t gamma_lut_white_frames_ = 0;
  uint8_t gamma_lut_min_rgb_ = 0;
  uint8_t gamma_lut_max_rgb_ = 255;
  uint32_t anomaly_logs_emitted_ = 0;

  // Triple-buffered Swapchain (non-headless) or offscreen present target.
  DkMemBlock swap_mem_{};
  std::array<DkImage, kNumSwapchainBuffers> swap_images_{};
  DkSwapchain swapchain_{};
  DkImage offscreen_present_{};
  ImageSlabAlloc offscreen_present_alloc_{};
  // Pass 35: AMD MIT FSR 1.0 intermediate 1280x720 RGBA8 EASU targets (one per
  // in-flight frame, uncompressed ROP layout, immutable 2D descriptors for RCAS).
  std::array<DkImage, kFramesInFlight> fsr_easu_images_{};
  std::array<ImageSlabAlloc, kFramesInFlight> fsr_easu_allocs_{};
  std::array<uint32_t, kFramesInFlight> fsr_easu_desc_ids_{UINT32_MAX, UINT32_MAX};
  bool last_swap_used_fsr_ = false;
  uint32_t last_swap_active_w_ = 0;
  uint32_t last_swap_active_h_ = 0;
  bool vsync_enabled_ = true;

  mutable std::recursive_mutex gamma_lut_mutex_;
  bool gamma_ramp_written_ = false;
  bool gamma_ramp_is_pwl_ = false;
  bool gamma_lut_dirty_ = true;
  bool gamma_lut_uploaded_ = false;
  float cached_gamma_lut_[256][4]{};
  uint8_t cached_gamma_lut_u8_[256 * 4]{};

  // Rolling 60 FPS phase-split frame telemetry.
  std::chrono::steady_clock::time_point perf_window_start_{};
  std::chrono::steady_clock::time_point last_swap_end_tp_{};
  std::chrono::steady_clock::time_point frame_rec_begin_tp_{};
  bool have_last_swap_end_ = false;
  uint64_t perf_window_frames_ = 0;
  uint64_t perf_window_draws_ = 0;
  uint64_t perf_window_record_us_ = 0;
  uint64_t perf_window_rec_cpu_ticks_ = 0;
  uint64_t perf_window_gpu_ns_ = 0;
  uint64_t perf_window_gpu_samples_ = 0;
  uint64_t perf_window_fence_us_ = 0;
  uint64_t perf_window_acq_us_ = 0;
  uint64_t perf_window_gap_us_ = 0;
  uint32_t perf_window_cmd_ovf_ = 0;
  uint64_t perf_window_tex_new_base_ = 0;
  uint64_t perf_window_tex_reup_base_ = 0;
  uint64_t perf_window_up_ovf_base_ = 0;
  uint64_t perf_window_ubo_emitted_base_ = 0;
  uint64_t perf_window_ubo_skipped_base_ = 0;
  uint64_t cmd_overflow_total_ = 0;
  uint64_t early_z_draws_ = 0;
  uint64_t depth_alpha_draws_ = 0;
  uint64_t unsigned_ps_draws_ = 0;
  uint64_t noop_draws_skipped_ = 0;
  uint64_t vs_fetch_uploads_ = 0;
  uint64_t ps_fetch_uploads_ = 0;
  uint64_t vs_float_dirty_skips_ = 0;
  uint64_t ps_float_dirty_skips_ = 0;
  uint64_t sys_ubo_uploads_ = 0;
  uint32_t last_vs_fetch_push_off_ = 0;
  uint32_t last_vs_fetch_push_sz_ = 0;
  uint32_t last_ps_fetch_push_off_ = 0;
  uint32_t last_ps_fetch_push_sz_ = 0;
  uint32_t last_ps_fetch_patched_dw3_ = 0;
  uint64_t last_ps_fetch_exp_sig_ = 0;

  // Non-atomic recorder-thread hot counters (synced to atomics in IssueSwap /
  // counters() to avoid ~30,000 ARMv8.0 LL/SC fetch_add loops per frame!).
  uint64_t draws_issued_local_ = 0;
  uint64_t draws_recorded_local_ = 0;
  uint64_t copies_issued_local_ = 0;
  uint64_t static_vb_hits_local_ = 0;
  uint64_t dyn_vb_copies_local_ = 0;
  uint64_t static_ib_hits_local_ = 0;
  uint64_t dyn_ib_swaps_local_ = 0;
  uint64_t state_binds_emitted_local_ = 0;
  uint64_t state_binds_skipped_local_ = 0;
  uint64_t ubo_uploads_emitted_local_ = 0;
  uint64_t ubo_uploads_skipped_local_ = 0;

  const LoadedDkShader* GetOrProbeEarlyZPs(Deko3dShader* ps);
  const LoadedDkShader* GetOrProbeDepthAlphaPs(Deko3dShader* ps);
  const LoadedDkShader* GetOrProbeEarlyZUnsignedPs(Deko3dShader* ps);
  const LoadedDkShader* GetOrProbeStdUnsignedPs(Deko3dShader* ps);
  bool ArePsTexturesAllUnsigned(const rex::graphics::RegisterFile& regs,
                                uint32_t used_tex_mask) const;
  uint64_t ComputeFetchExpBiasSignature(const rex::graphics::RegisterFile& regs,
                                        uint32_t used_tex_mask) const;
  bool TryExecuteDepthOnlyRectClear(rex::graphics::xenos::PrimitiveType prim_type,
                                    uint32_t index_count,
                                    const IndexBufferInfo* index_buffer_info,
                                    Deko3dShader* vs,
                                    const LoadedDkShader* ps_dk,
                                    uint32_t normalized_color_mask,
                                    rex::graphics::reg::RB_DEPTHCONTROL normalized_depth_ctrl);

  Deko3dSlabPool slab_pool_;
  Deko3dShaderPack shader_pack_;
  Deko3dTextureCache texture_cache_;
  Deko3dRtCache rt_cache_;

  LoadedDkShader builtin_test_vs_{};
  LoadedDkShader builtin_test_ps_{};
  std::unordered_map<uint64_t, const LoadedDkShader*> synthetic_shaders_;
  std::unordered_map<uint64_t, std::unique_ptr<Deko3dShader>> shader_cache_;

  std::atomic<uint64_t> shaders_loaded_{0};
  std::atomic<uint64_t> shaders_matched_dkpk_{0};
  std::atomic<uint64_t> draws_issued_{0};
  std::atomic<uint64_t> draws_recorded_gpu_{0};
  std::atomic<uint64_t> copies_issued_{0};
  std::atomic<uint64_t> swaps_issued_{0};
  std::atomic<uint64_t> static_vb_hits_{0};
  std::atomic<uint64_t> dyn_vb_copies_{0};
  std::atomic<uint64_t> static_ib_hits_{0};
  std::atomic<uint64_t> dyn_ib_swaps_{0};
  std::atomic<uint64_t> state_binds_emitted_{0};
  std::atomic<uint64_t> state_binds_skipped_{0};
  std::atomic<uint64_t> ubo_uploads_emitted_{0};
  std::atomic<uint64_t> ubo_uploads_skipped_{0};
  mutable std::atomic<uint64_t> shader_hash_fast_hits_{0};

  struct LastDrawSnapshot {
    uint32_t prim = 0;
    uint32_t index_count = 0;
    uint32_t has_ib = 0;
    uint32_t norm_mask = 0;
    uint32_t rt_w = 0, rt_h = 0;
    uint32_t fetch0_raw = 0, fetch1_raw = 0;
    uint32_t fetch0_staged = 0;
    uint32_t has_vs = 0, has_gs = 0, has_ps = 0;
    uint32_t vs_entry = 0, ps_entry = 0;
    float v0[8]{};
    float vs_c0[4]{};
    float ps_c0[4]{};
    DkViewport vp{};
    DkScissor sc{};
    float ndc_scale[3]{};
    float ndc_offset[3]{};
    uint32_t cws_masks = 0;
    uint32_t blend_mask = 0;
    uint32_t cull_mode = 0;
    uint32_t poly_front = 0;
    uint32_t z_enable = 0;
    uint32_t st_enable = 0;
  };
  LastDrawSnapshot last_draw_snap_{};
  uint32_t frame_draws_cur_ = 0;
  uint32_t prev_frame_draws_ = 0;
  uint8_t first_3d_trace_state_ = 0;  // 0=wait(>=100), 1=trace_3d, 2=wait(>=400), 3=trace_live, 4=done
  uint32_t live_draw_trace_lines_ = 0;
  uint8_t cockpit_trace_state_ = 0;   // 0=idle, 1=armed_next_frame, 2=tracing, 3=done
  uint32_t cockpit_draw_lines_ = 0;
  uint32_t cockpit_needle_lines_ = 0;
  uint32_t cockpit_unmatched_skips_ = 0;
  uint32_t unmatched_shaders_logged_ = 0;
  uint32_t unmatched_shaders_dumped_ = 0;
};

class Deko3dGraphicsSystem final : public rex::graphics::GraphicsSystem {
 public:
  explicit Deko3dGraphicsSystem(bool headless = true);
  ~Deko3dGraphicsSystem() override;

  std::string name() const override { return "Deko3d"; }

  rex::X_STATUS SetupPresentation(::rex::ui::WindowedAppContext* app_context) override;

  Deko3dCommandProcessor* deko_command_processor() const {
    return static_cast<Deko3dCommandProcessor*>(command_processor_.get());
  }

  // Pass 27: Deko3dTextureCache serves the daytime shadows-off lit mask purely
  // in GPU texture lookup (kLitShadowMaskDescId, gated on exact format & dims).
  // Advance *resolves on every KeepShadowsOff() poll once the shadow mask has
  // been detected so KeepShadowsOff sets SkipShadowMapUnlessCockpit=true on
  // all render scenarios while NEVER calling std::fill(..., 0x00FFFF00u) over
  // guest physical RAM (which otherwise clobbers World Map DXT1 tiles
  // high-1-0.xds / high-1-1.xds when FH1 frees the 3D scene heap!).
  bool fh1_shadow_mask(uint32_t* base, uint32_t* length, uint32_t* resolves) const override {
    if (!rex::graphics::GraphicsSystem::fh1_shadow_mask(base, length, resolves)) {
      return false;
    }
    if (resolves) {
      *resolves = synthetic_shadow_mask_resolves_.fetch_add(1u, std::memory_order_relaxed) + 1u;
    }
    return true;
  }

 protected:
  void CreateProvider(bool with_presentation) override;
  std::unique_ptr<rex::graphics::CommandProcessor> CreateCommandProcessor() override;

 private:
  bool headless_ = true;
  mutable std::atomic<uint32_t> synthetic_shadow_mask_resolves_{0};
};

}  // namespace fh1::deko3d
