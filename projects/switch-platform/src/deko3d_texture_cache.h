// SPDX-License-Identifier: BSD-3-Clause
// deko3d_texture_cache.h -- High-performance Xenos texture untiler (ARM64 NEON
// endian swap, specialized block untiling, mipmaps, signed/depth/CTX1/DXT3A,
// adaptive-decay dynamic revalidation), LRU GPU DkImage cache, dimension-safe
// fallbacks, EDRAM-resolved alias map, and FH1 lit shadow-mask override.

#pragma once

#include <array>
#include <cstdint>
#include <unordered_map>
#include <vector>

#include <deko3d.h>

#include <rex/graphics/xenos.h>
#include <rex/system/xmemory.h>

#include "deko3d_shader_abi.h"
#include "deko3d_slab_pool.h"

namespace fh1::deko3d {

class Deko3dTextureCache {
 public:
  static constexpr uint32_t kMaxImageDescriptors = 8192;
  static constexpr uint32_t kMaxSamplerDescriptors = 256;

  // Reserved built-in image descriptor slots (never evicted or overwritten):
  static constexpr uint32_t kFallback2DArrayDescId = 0;
  static constexpr uint32_t kFallbackCubeDescId    = 1;
  static constexpr uint32_t kFallback3DDescId      = 2;
  static constexpr uint32_t kLitShadowMaskDescId   = 3;
  static constexpr uint32_t kGammaLutDescId        = 4;     // Pass 28: 256x1 RGBA8 SwapBlit gamma LUT
  static constexpr uint32_t kFirstPersistentDescId = 5;     // [5..1023]: RT/resolved/cubemap/alt-view descs
  static constexpr uint32_t kFirstTextureDescId    = 1024;  // [1024..8191]: LRU guest textures

  Deko3dTextureCache() = default;
  ~Deko3dTextureCache();

  Deko3dTextureCache(const Deko3dTextureCache&) = delete;
  Deko3dTextureCache& operator=(const Deko3dTextureCache&) = delete;

  bool Initialize(DkDevice device, Deko3dSlabPool* slab_pool, rex::memory::Memory* memory);
  void Shutdown();
  void SetTestPhysicalMemory(uint8_t* base, uint32_t size) {
    test_phys_base_ = base;
    test_phys_size_ = size;
  }

  // Advance frame counter (drives adaptive dynamic texture revalidation & LRU).
  void BeginFrame();
  void InvalidateFastCache() { ++fast_cache_epoch_; }
  uint64_t cache_epoch() const { return fast_cache_epoch_; }

  // Bind image + sampler descriptor heaps into the active command buffer.
  void BindDescriptorSets(DkCmdBuf cmdbuf) const;

  // Register an immutable persistent 2D descriptor for an EDRAM color/depth RT
  // so 3D-engine resolve copy shaders can sample it via texelFetch.
  uint32_t RegisterCopySource2D(const DkImage& image, bool is_depth);
  void UpdateCopySource2D(uint32_t desc_id, const DkImage& image, bool is_depth);

  // Register an immutable persistent 2DArray descriptor for sampling a color RT
  // or resolved target without ever mutating an in-flight descriptor on CPU.
  // When `swap_rb` is true, initializes the TIC view with BGRA component swizzle
  // for O(1) zero-copy Xenos RB_COPY_DEST_INFO::copy_dest_swap resolves.
  uint32_t RegisterArrayView2D(const DkImage& image, bool swap_rb = false);

  // Register (or update) a GPU-resolved EDRAM image keyed by guest physical
  // base address (4K aligned). When `existing_array_desc_id != UINT32_MAX`,
  // reuses that immutable descriptor without overwriting image_descs_ in place!
  // `exp_bias` carries any deferred RB_COPY_DEST_INFO::copy_dest_exp_bias folded
  // via O(1) zero-copy resolve (patched into kUboFetch dword_3[18:13] on draw).
  uint32_t RegisterResolvedSurface(uint32_t guest_base_addr, const DkImage& image,
                                   uint32_t width, uint32_t height, DkImageFormat format,
                                   uint32_t existing_array_desc_id = UINT32_MAX,
                                   bool swapped_rb = false,
                                   int8_t exp_bias = 0);

  // Fast O(1) lookup for zero-copy exp_bias folding (zero overhead when empty).
  bool has_resolved_exp_bias() const { return exp_bias_count_ != 0u; }
  bool CanTrackResolvedExpBias(uint32_t guest_base_addr) const {
    if (exp_bias_count_ < exp_bias_entries_.size()) return true;
    const uint32_t key = guest_base_addr & ~0xFFFu;
    for (uint32_t i = 0; i < exp_bias_count_; ++i) {
      if (exp_bias_entries_[i].first == key) return true;
    }
    return false;
  }
  int8_t LookupResolvedExpBias(uint32_t guest_base_addr) const {
    if (exp_bias_count_ == 0u) return 0;
    const uint32_t key = guest_base_addr & ~0xFFFu;
    for (uint32_t i = 0; i < exp_bias_count_; ++i) {
      if (exp_bias_entries_[i].first == key) {
        return exp_bias_entries_[i].second;
      }
    }
    return 0;
  }

  // Notify texture cache that FH1 resolved its screen shadow mask at guest_base
  // on the current frame. Enables zero-copy lit shadow-mask override when
  // pinyon_shift_fh1_shadows=false without clobbering guest physical RAM.
  void NoteFh1ShadowMaskResolved(uint32_t guest_base_addr,
                                 uint32_t width = 1280u,
                                 uint32_t height = 720u);

  // Look up a previously resolved EDRAM surface by guest physical address.
  bool FindResolvedSurface(uint32_t guest_base_addr, uint32_t* out_image_id,
                           uint32_t* out_width = nullptr, uint32_t* out_height = nullptr) const;

  // Resolve a Xenos texture fetch constant + sampler parameters into a combined
  // deko3d DkResHandle, untiling & uploading guest texels (with mipmaps) if
  // needed, and re-uploading in-place when dynamic guest RAM changes.
  // Defers GPU copy/descriptor barriers until FlushPendingUploadBarrier() so
  // multi-texture draws and streaming bursts emit ONE barrier instead of N!
  DkResHandle RequestCombinedHandle(DkCmdBuf cmdbuf,
                                    const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch,
                                    const DkpkSamplerBinding& binding);

  // Flushes any deferred texture upload / descriptor invalidation barriers in
  // one coalesced dkCmdBufBarrier before the next GPU draw.
  void FlushPendingUploadBarrier(DkCmdBuf cmdbuf);
  bool has_pending_upload_barrier() const {
    return pending_upload_barrier_full_ || pending_upload_inv_flags_ != 0u;
  }
  uint64_t upload_barriers_flushed() const { return upload_barriers_flushed_; }

  // Compute combined guest+host swizzle (12-bit packed) matching
  // SpirvShaderTranslator's XeSystemConstants::texture_swizzles ABI.
  static uint32_t ComputeHostTextureSwizzle(
      const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch);

  // Pass 21: Returns true when Deko3dTextureCache will decode kGamma on RGB in
  // 0-cycle Maxwell hardware (_sRGB TIC view), so PopulateSystemConstants clears
  // raw RGB kGamma -> kUnsigned and the pixel shader skips software gamma math!
  bool ShouldClearGammaSign(const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch) const;

  // Test/diagnostic counters for Pass 21/23 hardware TIC views & mip-clamping.
  uint64_t hw_srgb_view_count() const { return hw_srgb_views_; }
  uint64_t alt_swizzle_view_count() const { return alt_swizzle_views_; }
  uint64_t mip_clamped_textures_count() const { return mip_clamped_textures_; }
  bool FindCachedTextureDims(uint32_t guest_base_addr, uint32_t* out_w, uint32_t* out_h) const {
    const uint32_t page = guest_base_addr >> 12;
    for (const auto& [k, t] : textures_) {
      if (k.base_page == page) {
        if (out_w) *out_w = t.width;
        if (out_h) *out_h = t.height;
        return true;
      }
    }
    return false;
  }
  const DkImage* FindCachedTextureImage(uint32_t guest_base_addr,
                                        uint32_t* out_alloc_bytes = nullptr) const {
    const uint32_t page = guest_base_addr >> 12;
    for (const auto& [k, t] : textures_) {
      if (k.base_page == page) {
        if (out_alloc_bytes) *out_alloc_bytes = t.alloc.size;
        return &t.image;
      }
    }
    return nullptr;
  }
  bool InitCachedTexture3DSliceImage(uint32_t guest_base_addr, uint32_t z,
                                     DkImage* out_img) const;
  void SetTestFh1ShadowsOff(bool off) {
    fh1_shadows_off_ = off;
    ++fast_cache_epoch_;
    ++static_fast_epoch_;
  }

  // Dimension-matched fallback descriptor IDs.
  static uint32_t FallbackImageIdForDimension(uint8_t dim);

  uint32_t fallback_image_id() const { return kFallback2DArrayDescId; }
  uint32_t default_linear_sampler_id() const { return 0; }
  uint32_t default_nearest_sampler_id() const { return 1; }
  DkResHandle MakeSwapHandle(uint32_t image_id) const {
    return dkMakeTextureHandle(image_id, default_linear_sampler_id());
  }
  DkResHandle MakeNearestHandle(uint32_t image_id) const {
    return dkMakeTextureHandle(image_id, default_nearest_sampler_id());
  }
  // Pass 28: Pre-copy hook invoked ONLY on DMA copy-engine miss/assembly so
  // Maxwell Tiled Caching flushes & disables before Copy Engine commands run!
  void SetPreCopyCallback(void (*fn)(void*, DkCmdBuf), void* ctx) {
    pre_copy_cb_ = fn;
    pre_copy_ctx_ = ctx;
  }

  // Pass 28: Hardware-cached 256x1 RGBA8 gamma LUT texture for SwapBlit.
  void UploadGammaLut(DkCmdBuf cmdbuf, const uint8_t rgba256[256 * 4]);
  DkResHandle gamma_lut_handle() const {
    return dkMakeTextureHandle(kGammaLutDescId, default_linear_sampler_id());
  }
  const DkImage* gamma_lut_image() const {
    return gamma_lut_alloc_.valid() ? &gamma_lut_image_ : nullptr;
  }

  uint32_t cached_texture_count() const { return static_cast<uint32_t>(textures_.size()); }
  uint32_t resolved_surface_count() const { return static_cast<uint32_t>(resolved_surfaces_.size()); }
  uint64_t textures_uploaded_count() const { return textures_uploaded_; }
  uint64_t dynamic_reupload_count() const { return dynamic_reuploads_; }
  uint64_t eviction_count() const { return evictions_; }
  uint64_t resolved_cubemap_face_copies() const { return cubemap_face_copies_; }
  uint64_t fast_cache_hits() const { return fast_cache_hits_; }
  bool shadow_mask_detected() const { return shadow_mask_base_ != 0; }
  uint64_t shadow_mask_lit_hits() const { return shadow_mask_lit_hits_; }
  uint32_t sampler_count() const { return static_cast<uint32_t>(samplers_.size()); }

  void SetOneShotTraceEnabled(bool enabled) {
    trace_enabled_ = enabled;
    if (enabled) trace_lines_emitted_ = 0;
  }

 private:
  struct TextureKey {
    uint32_t base_page = 0;
    uint32_t mip_page = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t depth = 1;
    uint16_t pitch = 0;
    uint8_t format = 0;
    uint8_t dimension = 0;
    uint8_t tiled = 0;
    uint8_t packed_mips = 0;
    uint8_t endian = 0;
    uint8_t mip_count = 1;
    uint8_t is_signed = 0;
    bool operator==(const TextureKey& o) const {
      return base_page == o.base_page && mip_page == o.mip_page &&
             width == o.width && height == o.height && depth == o.depth &&
             pitch == o.pitch && format == o.format && dimension == o.dimension &&
             tiled == o.tiled && packed_mips == o.packed_mips && endian == o.endian &&
             mip_count == o.mip_count && is_signed == o.is_signed;
    }
  };
  struct TextureKeyHash {
    size_t operator()(const TextureKey& k) const noexcept {
      uint64_t h = uint64_t(k.base_page) * 0x9E3779B97F4A7C15ULL;
      h ^= uint64_t(k.mip_page) * 0xBF58476D1CE4E5B9ULL;
      h ^= (uint64_t(k.width) << 32) | uint64_t(k.height);
      h ^= ((uint64_t(k.pitch) << 40) | (uint64_t(k.depth) << 20) | (uint64_t(k.format) << 12) |
            (uint64_t(k.dimension) << 8) | (uint64_t(k.mip_count) << 4) |
            (uint64_t(k.is_signed) << 3) | (uint64_t(k.tiled) << 2) |
            (uint64_t(k.packed_mips) << 1)) ^ uint64_t(k.endian);
      return static_cast<size_t>(h ^ (h >> 33));
    }
  };
  struct AltViewDesc {
    uint16_t swizzle = 0;
    uint8_t srgb = 0;
    uint32_t descriptor_id = UINT32_MAX;
  };
  struct CachedTexture {
    DkImage image{};
    ImageSlabAlloc alloc{};
    DkImageType view_type = DkImageType_2DArray;
    DkImageFormat dk_format = DkImageFormat_None;
    uint32_t descriptor_id = UINT32_MAX;
    uint16_t default_swizzle = 0;
    uint8_t default_srgb = 0;
    uint8_t base_mip_skip = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    uint32_t base_byte_size = 0;
    uint64_t content_hash = 0;
    uint64_t last_checked_frame = 0;
    uint64_t last_used_frame = 0;
    uint16_t unchanged_checks = 0;
    bool is_dynamic = false;
    std::vector<AltViewDesc> alt_views;
  };
  struct ResolvedInfo {
    uint32_t descriptor_id = UINT32_MAX;
    DkImage image{};
    uint32_t width = 0;
    uint32_t height = 0;
    DkImageFormat dk_format = DkImageFormat_RGBA8_Unorm;
    uint64_t generation = 0;
    bool swapped_rb = false;
    int8_t exp_bias = 0;
  };
  struct ResolvedCubemapKey {
    uint32_t base_addr = 0;
    uint32_t width = 0;
    uint32_t height = 0;
    DkImageFormat format = DkImageFormat_RGBA8_Unorm;
    uint8_t swapped_rb = 0;
    bool operator==(const ResolvedCubemapKey& o) const {
      return base_addr == o.base_addr && width == o.width &&
             height == o.height && format == o.format &&
             swapped_rb == o.swapped_rb;
    }
  };
  struct ResolvedCubemapKeyHash {
    size_t operator()(const ResolvedCubemapKey& k) const noexcept {
      uint64_t h = uint64_t(k.base_addr) * 0x9E3779B97F4A7C15ULL;
      h ^= (uint64_t(k.width) << 24) ^ (uint64_t(k.height) << 8) ^
           uint64_t(k.format) ^ (uint64_t(k.swapped_rb) << 40);
      return static_cast<size_t>(h ^ (h >> 33));
    }
  };
  struct ResolvedCubemap {
    DkImage image{};
    ImageSlabAlloc alloc{};
    uint32_t descriptor_id = UINT32_MAX;
    uint64_t face_gen[6]{};
  };

  uint32_t GetOrCreatePersistentView(uint32_t base_desc_id, const DkImage& image,
                                     DkImageType view_type, DkImageFormat base_format,
                                     uint32_t swz12, bool want_srgb);
  uint32_t GetOrCreateCachedTexView(CachedTexture& tex, uint32_t swz12, bool want_srgb);

  uint32_t TryAssembleResolvedCubemap(DkCmdBuf cmdbuf,
                                      const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch,
                                      uint32_t guest_addr, uint32_t w, uint32_t h,
                                      bool* out_swapped_rb = nullptr,
                                      DkImageFormat* out_fmt = nullptr,
                                      const DkImage** out_image = nullptr);

  void EnsureFallbacksUploaded(DkCmdBuf cmdbuf);
  uint32_t AllocPersistentDescriptor();
  uint32_t AllocTextureDescriptor();
  bool EvictLeastRecentlyUsed(uint32_t target_count = 16);
  uint32_t GetOrCreateSampler(const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch,
                              const DkpkSamplerBinding& binding,
                              bool* out_created = nullptr);
  bool UploadGuestTexture(DkCmdBuf cmdbuf,
                          const rex::graphics::xenos::xe_gpu_texture_fetch_t& fetch,
                          const TextureKey& key, CachedTexture* inout_tex,
                          bool reupload_in_place);

  DkDevice device_{};
  Deko3dSlabPool* slab_pool_ = nullptr;
  rex::memory::Memory* memory_ = nullptr;
  uint8_t* test_phys_base_ = nullptr;
  uint32_t test_phys_size_ = 0;

  DkMemBlock image_desc_mem_{};
  DkImageDescriptor* image_descs_ = nullptr;
  DkGpuAddr image_desc_gpu_ = 0;
  uint32_t next_persistent_desc_ = kFirstPersistentDescId;
  uint32_t next_tex_desc_ = kFirstTextureDescId;
  std::vector<uint32_t> free_tex_descs_;

  DkMemBlock sampler_desc_mem_{};
  DkSamplerDescriptor* sampler_descs_ = nullptr;
  DkGpuAddr sampler_desc_gpu_ = 0;
  uint32_t next_sampler_desc_ = 2;  // 0 = linear clamp, 1 = nearest clamp

  // 4 built-in 1x1 fallback images (2DArray, Cubemap, 3D, LitShadowMask).
  DkImage fallback_2d_image_{};
  ImageSlabAlloc fallback_2d_alloc_{};
  DkImage fallback_cube_image_{};
  ImageSlabAlloc fallback_cube_alloc_{};
  DkImage fallback_3d_image_{};
  ImageSlabAlloc fallback_3d_alloc_{};
  DkImage lit_shadow_image_{};
  ImageSlabAlloc lit_shadow_alloc_{};
  DkImage gamma_lut_image_{};
  ImageSlabAlloc gamma_lut_alloc_{};
  bool fallbacks_uploaded_ = false;

  // FH1 screen shadow-mask tracking for zero-copy pinyon_shift_fh1_shadows=false.
  uint32_t shadow_mask_base_ = 0;
  uint32_t shadow_mask_w_ = 0;
  uint32_t shadow_mask_h_ = 0;
  uint64_t shadow_mask_resolved_frame_ = 0;
  uint64_t shadow_mask_other_resolved_frame_ = 0;
  bool fh1_shadows_off_ = false;

  uint64_t frame_index_ = 1;
  uint64_t resolved_gen_counter_ = 0;
  uint64_t textures_uploaded_ = 0;
  uint64_t dynamic_reuploads_ = 0;
  uint64_t evictions_ = 0;
  uint64_t cubemap_face_copies_ = 0;
  uint64_t shadow_mask_lit_hits_ = 0;
  uint64_t fast_cache_hits_ = 0;
  uint64_t fast_cache_epoch_ = 1;
  uint64_t static_fast_epoch_ = 1;
  uint64_t upload_barriers_flushed_ = 0;
  uint64_t hw_srgb_views_ = 0;
  uint64_t alt_swizzle_views_ = 0;
  uint64_t mip_clamped_textures_ = 0;
  void (*pre_copy_cb_)(void*, DkCmdBuf) = nullptr;
  void* pre_copy_ctx_ = nullptr;
  bool pending_upload_barrier_full_ = false;
  uint32_t pending_upload_inv_flags_ = 0;
  int32_t fast_cache_aniso_cap_ = 4;
  bool trace_enabled_ = false;
  uint32_t trace_lines_emitted_ = 0;

  // Pass 33: 2-way set-associative L1 cache (1024 sets x 2 ways = 2048 entries,
  // same footprint as before, eliminates direct-mapped hash-collision thrashing).
  static constexpr uint32_t kFastCacheSets = 1024u;
  struct FastTexCacheEntry {
    uint64_t epoch = 0;
    uint64_t valid_until_frame = 0;
    uint32_t dwords[6]{};
    uint32_t binding_packed = 0;
    DkResHandle handle = 0;
    uint8_t is_static = 0;
  };
  struct FastTexCacheSet {
    FastTexCacheEntry ways[2]{};
    uint8_t next_victim = 0;
  };
  std::array<FastTexCacheSet, kFastCacheSets> fast_cache_{};
  // Persistent cached scratch buffer so tiled/endian-swapped texture uploads
  // NEVER perform read-modify-write on CpuUncached upload ring memory!
  std::vector<uint8_t> untile_scratch_;

  std::array<std::pair<uint32_t, int8_t>, 16> exp_bias_entries_{};
  uint32_t exp_bias_count_ = 0;

  std::unordered_map<TextureKey, CachedTexture, TextureKeyHash> textures_;
  std::unordered_map<uint32_t, ResolvedInfo> resolved_surfaces_;
  std::unordered_map<ResolvedCubemapKey, ResolvedCubemap, ResolvedCubemapKeyHash> resolved_cubemaps_;
  std::unordered_map<uint64_t, uint32_t> resolved_view_descs_;
  std::unordered_map<uint64_t, uint32_t> samplers_;
};

}  // namespace fh1::deko3d
