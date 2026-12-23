// SPDX-License-Identifier: BSD-3-Clause
// deko3d_rt_cache.h -- Xenos EDRAM color/depth render target cache with
// redundant-bind elimination, O(1) zero-copy resolve image swap, ZCULL-safe
// deferred clears, non-stalling <=4096-texel HDR auto-exposure readback, and
// FH1 screen shadow-mask detection for Switch deko3d.

#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <deko3d.h>

#include <rex/graphics/register_file.h>
#include <rex/graphics/registers.h>
#include <rex/graphics/xenos.h>
#include <rex/system/xmemory.h>

#include "deko3d_shader_pack.h"
#include "deko3d_slab_pool.h"
#include "deko3d_texture_cache.h"

namespace fh1::deko3d {

class Deko3dRtCache {
 public:
  static constexpr uint32_t kMaxReadbackFrames = 2u;
  static constexpr uint32_t kReadbackSliceBytes = 256u * 1024u;  // 256 KiB per frame slot
  static constexpr uint32_t kSmallReadbackMaxTexels = 4096u;     // e.g. 64x64 HDR luminance

  Deko3dRtCache() = default;
  ~Deko3dRtCache();

  Deko3dRtCache(const Deko3dRtCache&) = delete;
  Deko3dRtCache& operator=(const Deko3dRtCache&) = delete;

  bool Initialize(DkDevice device, Deko3dSlabPool* slab_pool,
                  Deko3dTextureCache* texture_cache, Deko3dShaderPack* shader_pack);
  void Shutdown();

  // Must be called at the start of every command buffer / after IssueSwap so
  // the next BindRenderTargets re-emits hardware RT bindings.
  void InvalidateBoundTargets() {
    rt_binding_valid_ = false;
    bound_color_rts_.fill(nullptr);
    bound_depth_rt_ = nullptr;
    bound_color_slots_ = 0;
    last_bind_epoch_ = 0;
    copy_pipe_bound_ = false;
    copy_bound_ps_ = nullptr;
  }

  void InvalidateCopyPipeline() {
    copy_pipe_bound_ = false;
    copy_bound_ps_ = nullptr;
  }

  // Pass 23/28: Track whether any 3D draw or clear wrote to an EDRAM RT since the
  // last DkBarrier_Primitives(Image), plus Maxwell TiledCache & ResolveCopy UBO cache.
  void ResetFrameBarrierState() {
    rt_dirty_since_barrier_ = false;
    draws_since_resolve_ = 0;
    tiled_cache_active_ = false;
    last_rcp_gpu_ = 0;
    last_rcp_sz_ = 0;
    copy_pipe_bound_ = false;
    copy_bound_ps_ = nullptr;
  }
  void SetTiledCacheEnabled(bool enabled) { tiled_cache_enabled_ = enabled; }
  bool tiled_cache_enabled() const { return tiled_cache_enabled_; }
  bool tiled_cache_active() const { return tiled_cache_active_; }
  void FlushTiledCache(DkCmdBuf cmdbuf, bool disable);
  void MarkRtDirty() {
    rt_dirty_since_barrier_ = true;
    ++draws_since_resolve_;
  }

  // Drains completed <=4096-texel GPU->CPU HDR readbacks for `frame_slot` into
  // guest physical RAM right after frame_fences_[frame_slot] finishes (zero stall).
  void DrainCompletedReadbacks(uint32_t frame_slot, rex::memory::Memory* memory,
                               uint8_t* test_phys_base = nullptr,
                               uint32_t test_phys_size = 0);

  // Ensures EDRAM color targets (RT0..RT3) and depth target matching the
  // current RegisterFile state exist, binds them (eliding redundant binds), and
  // executes any ZCULL-safe deferred clears right after binding.
  // `min_rt_height` ensures untiled Tile 0 allocates full screen height (e.g. 720/540).
  uint32_t BindRenderTargets(DkCmdBuf cmdbuf,
                             const rex::graphics::RegisterFile& regs,
                             uint32_t normalized_color_mask,
                             uint32_t* out_width = nullptr,
                             uint32_t* out_height = nullptr,
                             bool* out_cleared_any = nullptr,
                             uint32_t min_rt_height = 0,
                             bool need_depth = true,
                             uint64_t render_state_epoch = 0,
                             bool* out_shared_depth_alias = nullptr,
                             bool allow_shared_depth_alias = true,
                             const DkScissor* elide_rt0_cover_rect = nullptr);

  struct DepthClearRect {
    uint32_t x = 0;
    uint32_t y = 0;
    uint32_t w = 0;
    uint32_t h = 0;
  };

  // Pass 24: Hardware-executes Xenos depth-only kRectangleList clears (such as
  // D3D9's runtime clear VS 0x1E6883FCCDE1F688) directly on the authoritative 1x
  // depth surface and propagates tile-720 4x D24S8 -> 8_8_8_8 EDRAM color clears
  // (rendering.toml:336 & 1092).
  bool ExecuteDepthOnlyRectClears(DkCmdBuf cmdbuf,
                                  const rex::graphics::RegisterFile& regs,
                                  const std::vector<DepthClearRect>& rects,
                                  float host_depth,
                                  uint8_t stencil_mask,
                                  uint8_t stencil_ref);

  // Implements Xenos IssueCopy():
  // - O(1) zero-copy DkImage swap for matching full-size color resolves with clear,
  // - Multi-band predicated tiling stitching into full-height resolved targets,
  // - 3D-engine fullscreen resolve shader for cross-format/sub-rect/depth resolves,
  // - Non-stalling GPU->CPU staging readback for <=4096-texel HDR luminance surfaces,
  // - ZCULL-preserving deferred color & float24/unorm24 depth clears (unioned across bands),
  // - FH1 screen shadow-mask resolve detection.
  bool PerformCopyResolve(DkCmdBuf cmdbuf, const rex::graphics::RegisterFile& regs,
                          const rex::memory::Memory* memory,
                          uint32_t frame_slot = 0,
                          uint32_t fh1_scene_width = 0,
                          uint32_t fh1_scene_height = 0,
                          uint32_t* out_shadow_mask_base = nullptr,
                          uint32_t* out_shadow_mask_len = nullptr,
                          bool* out_mutated_pipeline = nullptr,
                          bool allow_small_readback_without_memory = false,
                          bool untile_tiling = false,
                          int32_t tiling_pass = -1,
                          bool direct_ubo = false,
                          bool untile_select_all = false,
                          uint64_t frame_number = 0,
                          bool skip_dead_bloom = false,
                          bool* out_bloom_skipped = nullptr,
                          bool* out_did_auto_exposure_rb = nullptr,
                          bool* out_empty_resolve = nullptr,
                          bool skip_dead_velocity = false,
                          bool* out_velocity_skipped = nullptr);

  void SetOneShotTraceEnabled(bool enabled, uint32_t max_lines = 96u) {
    trace_enabled_ = enabled;
    trace_max_lines_ = max_lines;
    if (enabled) trace_lines_emitted_ = 0;
  }

  uint32_t active_rt_count() const { return static_cast<uint32_t>(color_rts_.size()); }
  uint32_t resolved_count() const { return static_cast<uint32_t>(resolved_targets_.size()); }
  uint64_t rt_binds_emitted() const { return rt_binds_emitted_; }
  uint64_t rt_binds_skipped() const { return rt_binds_skipped_; }
  uint64_t zero_copy_resolves() const { return zero_copy_resolves_; }
  uint64_t zero_copy_exp_bias_resolves() const { return zero_copy_exp_bias_resolves_; }
  uint64_t band_resolves_stitched() const { return band_resolves_stitched_; }
  uint64_t untile_resolves_skipped() const { return untile_resolves_skipped_; }
  uint64_t resolve_barriers_elided() const { return resolve_barriers_elided_; }
  uint64_t shared_depth_alias_hits() const { return shared_depth_alias_hits_; }
  uint64_t depth_rect_clears_executed() const { return depth_rect_clears_executed_; }
  uint64_t tile720_color_alias_clears() const { return tile720_color_alias_clears_; }
  uint64_t deferred_clears_executed() const { return deferred_clears_executed_; }
  uint64_t deferred_clears_elided() const { return deferred_clears_elided_; }
  uint64_t tiled_cache_enables() const { return tiled_cache_enables_; }
  uint64_t tiled_cache_flushes() const { return tiled_cache_flushes_; }
  uint64_t rcp_ubo_reused() const { return rcp_ubo_reused_; }
  uint64_t copy_state_binds_skipped() const { return copy_state_binds_skipped_; }
  uint64_t small_readbacks_queued() const { return small_readbacks_queued_; }
  uint64_t small_readbacks_completed() const { return small_readbacks_completed_; }
  uint64_t empty_resolves_skipped() const { return empty_resolves_skipped_; }
  uint64_t bloom_resolves_skipped() const { return bloom_resolves_skipped_; }
  uint64_t bloom_targets_zeroed() const { return bloom_targets_zeroed_; }
  uint64_t velocity_resolves_skipped() const { return velocity_resolves_skipped_; }
  uint32_t pending_clear_count() const { return pending_clear_count_; }
  uint32_t hw_compressed_rt_count() const { return hw_compressed_rt_count_; }
  DkImageFormat last_color_rt0_format() const {
    return last_color_rts_[0] ? last_color_rts_[0]->dk_format : DkImageFormat_None;
  }
  uint32_t last_color_rt0_height() const {
    return last_color_rts_[0] ? last_color_rts_[0]->height : 0u;
  }
  uint32_t bound_width() const { return bound_w_; }
  uint32_t bound_height() const { return bound_h_; }

  // Diagnostic readback helpers for deko3d-xenos-render-test.
  const DkImage* last_color_rt0_image() const {
    return last_color_rts_[0] ? &last_color_rts_[0]->image : nullptr;
  }
  const DkImage* FindResolvedImage(uint32_t guest_base) const {
    const uint32_t aligned = guest_base & ~0xFFFu;
    for (const auto& [k, surf] : resolved_targets_) {
      if (k.guest_base == aligned) return &surf.image;
    }
    return nullptr;
  }
  bool IsLastColorRt0HwCompressed() const {
    return last_color_rts_[0] ? last_color_rts_[0]->hw_compressed : false;
  }
  bool IsResolvedHwCompressed(uint32_t guest_base) const {
    const uint32_t aligned = guest_base & ~0xFFFu;
    for (const auto& [k, surf] : resolved_targets_) {
      if (k.guest_base == aligned) return surf.hw_compressed;
    }
    return false;
  }

 private:
  // Keyed by EDRAM layout (base, pitch width, format, is_depth) — NOT scissor height —
  // so scissored sub-passes reuse the same EDRAM surface without losing prior draws.
  struct RtKey {
    uint32_t edram_base = 0;
    uint32_t width = 0;
    uint8_t format = 0;
    uint8_t is_depth = 0;
    bool operator==(const RtKey& o) const {
      return edram_base == o.edram_base && width == o.width &&
             format == o.format && is_depth == o.is_depth;
    }
  };
  struct RtKeyHash {
    size_t operator()(const RtKey& k) const noexcept {
      uint64_t h = (uint64_t(k.edram_base) << 32) | (uint64_t(k.width) << 16);
      h ^= (uint64_t(k.format) << 8) | k.is_depth;
      return static_cast<size_t>(h ^ (h >> 33));
    }
  };
  struct RtSurface {
    DkImage image{};
    ImageSlabAlloc alloc{};
    DkMemBlock dedicated_mem{};  // Dedicated 64 KiB-aligned memblock for DkImageFlags_HwCompression
    uint32_t edram_base = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t copy_src_desc_id = UINT32_MAX;
    uint32_t array_desc_id = UINT32_MAX;
    uint32_t array_desc_id_bgra = UINT32_MAX;
    DkImageFormat dk_format = DkImageFormat_RGBA8_Unorm;
    uint8_t xenos_format = 0;
    bool is_depth = false;
    bool hw_compressed = false;
    bool desc_dirty = true;  // true until first DkInvalidateFlags_Descriptors barrier

    // ZCULL-safe deferred clear state.
    bool pending_clear = false;
    float pending_clear_rgba[4]{};
    float pending_clear_depth = 1.0f;
    uint8_t pending_clear_stencil = 0;
    DkScissor pending_clear_scissor{};

    // Pass 24: Track exact frame & height of Tile-0 full-screen untiled resolve
    // so Tile 1/2 skips NEVER fire when Tile 0 did not expand on the current frame.
    uint64_t last_full_untile_frame = 0;
    uint32_t last_full_untile_height = 0;
    // Pass 29: True once a dead-bloom target has been cleared to (0,0,0,0) so
    // subsequent skipped bloom passes emit zero GPU commands!
    bool bloom_zeroed = false;
    // Pass 31: True once a dead-velocity target (640x360 0x1CA95000) has been
    // cleared to (0,0,0,0) when disable_motion_blur=true.
    bool vel_zeroed = false;
  };
  struct ResolvedKey {
    uint32_t guest_base = 0;
    uint32_t width = 0;
    DkImageFormat format = DkImageFormat_RGBA8_Unorm;
    bool operator==(const ResolvedKey& o) const {
      return guest_base == o.guest_base && width == o.width && format == o.format;
    }
  };
  struct ResolvedKeyHash {
    size_t operator()(const ResolvedKey& k) const noexcept {
      uint64_t h = uint64_t(k.guest_base) * 0x9E3779B97F4A7C15ULL;
      h ^= (uint64_t(k.width) << 16) ^ uint64_t(k.format);
      return static_cast<size_t>(h ^ (h >> 33));
    }
  };
  struct PendingReadback {
    uint32_t dest_base = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t pitch = 0;
    uint32_t bpp = 4;
    uint32_t staging_offset = 0;
    rex::graphics::xenos::Endian endian = rex::graphics::xenos::Endian::kNone;
  };

  bool AllocRtImageMemory(DkImageLayoutMaker& lm, bool allow_hw_comp,
                          DkImageLayout& out_layout, ImageSlabAlloc& out_slab,
                          DkMemBlock& out_dedicated, bool& out_compressed);
  void FreeRtMemoryDeferred(const RtSurface& surf);
  RtSurface* GetOrCreateColorRt(uint32_t edram_base, uint32_t width, uint32_t height,
                                rex::graphics::xenos::ColorRenderTargetFormat fmt);
  RtSurface* GetOrCreateDepthRt(uint32_t edram_base, uint32_t width, uint32_t height,
                                rex::graphics::xenos::DepthRenderTargetFormat fmt);
  bool GrowResolvedSurface(DkCmdBuf cmdbuf, RtSurface& surf, uint32_t new_height,
                           bool preserve_existing);
  RtSurface* GetOrCreateResolvedTarget(DkCmdBuf cmdbuf, uint32_t guest_base, uint32_t width,
                                       uint32_t min_height, DkImageFormat dk_format,
                                       bool preserve_on_grow = false);
  RtSurface* FindParentResolvedTarget(DkCmdBuf cmdbuf, uint32_t dest_base, uint32_t band_w,
                                      uint32_t band_h, uint32_t dest_pitch_w,
                                      DkImageFormat dk_format, uint32_t guest_bpp,
                                      uint32_t untile_band, uint32_t min_full_height,
                                      uint32_t* out_parent_base, uint32_t* out_dst_y);

  DkDevice device_{};
  Deko3dSlabPool* slab_pool_ = nullptr;
  Deko3dTextureCache* texture_cache_ = nullptr;
  Deko3dShaderPack* shader_pack_ = nullptr;

  // Double-buffered small HDR readback staging memblock (512 KiB).
  DkMemBlock readback_mem_{};
  uint8_t* readback_cpu_ = nullptr;
  DkGpuAddr readback_gpu_ = 0;
  std::array<uint32_t, kMaxReadbackFrames> readback_cursor_{};
  std::array<std::vector<PendingReadback>, kMaxReadbackFrames> pending_readbacks_;
  std::array<std::vector<DkMemBlock>, kMaxReadbackFrames> deferred_mem_frees_;
  uint32_t active_free_slot_ = 0;
  uint32_t hw_compressed_rt_count_ = 0;

  std::unordered_map<RtKey, RtSurface, RtKeyHash> color_rts_;
  std::unordered_map<RtKey, RtSurface, RtKeyHash> depth_rts_;
  std::unordered_map<ResolvedKey, RtSurface, ResolvedKeyHash> resolved_targets_;

  std::array<RtSurface*, 4> last_color_rts_{};
  RtSurface* last_depth_rt_ = nullptr;

  bool rt_binding_valid_ = false;
  std::array<RtSurface*, 4> bound_color_rts_{};
  RtSurface* bound_depth_rt_ = nullptr;
  uint32_t bound_color_slots_ = 0;
  uint64_t last_bind_epoch_ = 0;
  uint32_t last_bind_color_mask_ = 0;
  uint32_t last_bind_min_rt_h_ = 0;
  bool last_bind_need_depth_ = true;
  bool last_bind_allow_sda_ = true;
  uint32_t bound_w_ = 1280;
  uint32_t bound_h_ = 720;
  uint32_t pending_clear_count_ = 0;
  bool shadow_mask_logged_ = false;

  uint64_t rt_binds_emitted_ = 0;
  uint64_t rt_binds_skipped_ = 0;
  uint64_t zero_copy_resolves_ = 0;
  uint64_t zero_copy_exp_bias_resolves_ = 0;
  uint64_t band_resolves_stitched_ = 0;
  uint64_t untile_resolves_skipped_ = 0;
  uint64_t resolve_barriers_elided_ = 0;
  uint64_t shared_depth_alias_hits_ = 0;
  uint64_t depth_rect_clears_executed_ = 0;
  uint64_t tile720_color_alias_clears_ = 0;
  uint64_t deferred_clears_executed_ = 0;
  uint64_t deferred_clears_elided_ = 0;
  uint64_t tiled_cache_enables_ = 0;
  uint64_t tiled_cache_flushes_ = 0;
  uint64_t rcp_ubo_reused_ = 0;
  uint64_t copy_state_binds_skipped_ = 0;
  bool copy_pipe_bound_ = false;
  const DkShader* copy_bound_ps_ = nullptr;
  uint64_t small_readbacks_queued_ = 0;
  uint64_t small_readbacks_completed_ = 0;
  uint64_t empty_resolves_skipped_ = 0;
  uint64_t bloom_resolves_skipped_ = 0;
  uint64_t bloom_targets_zeroed_ = 0;
  uint64_t velocity_resolves_skipped_ = 0;
  bool last_bind_shared_depth_alias_ = false;
  bool rt_dirty_since_barrier_ = true;
  bool tiled_cache_enabled_ = false;
  bool tiled_cache_active_ = false;
  DkGpuAddr last_rcp_gpu_ = 0;
  uint32_t last_rcp_sz_ = 0;
  uint32_t last_rcp_raw_[8]{};
  uint32_t draws_since_resolve_ = 0;
  bool trace_enabled_ = false;
  uint32_t trace_lines_emitted_ = 0;
  uint32_t trace_max_lines_ = 96u;
};

}  // namespace fh1::deko3d
