// SPDX-License-Identifier: BSD-3-Clause
// deko3d_shader_pack.h -- Runtime loader for fh1_shaders.dkpk and built-in
// deko3d Maxwell shaders (Swap Blit + Gamma LUT & Test Xenos VS/PS).

#pragma once

#include <cstdint>
#include <cstdio>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

#include <deko3d.h>

#include "deko3d_shader_abi.h"
#include "deko3d_slab_pool.h"

namespace fh1::deko3d {

struct LoadedDkShader {
  DkShader shader{};
  DkpkEntry entry{};
  const DkpkSamplerBinding* bindings = nullptr;
  uint16_t binding_count = 0;
  bool valid = false;
};

class Deko3dShaderPack {
 public:
  Deko3dShaderPack() = default;
  ~Deko3dShaderPack();

  Deko3dShaderPack(const Deko3dShaderPack&) = delete;
  Deko3dShaderPack& operator=(const Deko3dShaderPack&) = delete;

  // Initializes built-in Swap/Test shaders into slab_pool and optionally loads
  // fh1_shaders.dkpk from disk (returns true even if pack file is absent so
  // built-in shaders still function in diagnostic tests). When `preload_payload`
  // is true, reads the entire .dkpk payload sequentially into RAM once at boot
  // to eliminate random microSD FAT32 fseek/fread stutters during 60 FPS driving.
  bool Initialize(Deko3dSlabPool* slab_pool, const char* dkpk_path = nullptr,
                  bool preload_payload = false);
  void Shutdown();

  // Binary-search (stage, ucode_hash) in loaded fh1_shaders.dkpk and lazily
  // upload its .dksh into the GPU shader code heap.
  const LoadedDkShader* FindOrUpload(uint8_t stage, uint64_t ucode_hash);

  // Built-in Swap Blit + 256-entry Gamma LUT + AMD MIT FSR 1.0 (EASU/RCAS) shaders.
  const DkShader* swap_vs() const { return builtin_ready_ ? &swap_vs_ : nullptr; }
  const DkShader* swap_ps() const { return builtin_ready_ ? &swap_ps_ : nullptr; }
  const DkShader* fsr_easu_ps() const { return builtin_ready_ ? &fsr_easu_ps_ : nullptr; }
  const DkShader* fsr_rcas_ps() const { return builtin_ready_ ? &fsr_rcas_ps_ : nullptr; }

  // Built-in 3D-engine EDRAM Resolve Copy shaders (color & depth).
  const DkShader* resolve_copy_color_ps() const {
    return builtin_ready_ ? &resolve_copy_color_ps_ : nullptr;
  }
  const DkShader* resolve_copy_depth_ps() const {
    return builtin_ready_ ? &resolve_copy_depth_ps_ : nullptr;
  }

  // Built-in Xbox 360 Geometry Shaders (Pass 28: interpolator-tiered to shrink
  // ISBE RAM & Maxwell GPRs from 209 GPR / 7.7 KiB down to 18-29 GPR / ~1.7 KiB!).
  const DkShader* rect_list_gs(uint32_t interp_count = 16u) const {
    if (!builtin_ready_) return nullptr;
    if (interp_count == 0u) return &rect_list_gs_0_;
    if (interp_count <= 1u) return &rect_list_gs_1_;
    if (interp_count <= 2u) return &rect_list_gs_2_;
    if (interp_count <= 4u) return &rect_list_gs_4_;
    if (interp_count <= 8u) return &rect_list_gs_8_;
    return &rect_list_gs_;
  }
  const DkShader* point_sprite_gs(uint32_t interp_count = 16u) const {
    if (!builtin_ready_) return nullptr;
    if (interp_count == 0u) return &point_sprite_gs_0_;
    if (interp_count <= 1u) return &point_sprite_gs_1_;
    if (interp_count <= 4u) return &point_sprite_gs_4_;
    return &point_sprite_gs_;
  }

  // Built-in Xenos-ABI test shaders (used by deko3d-xenos-render-test).
  const DkShader* test_xenos_vs() const { return builtin_ready_ ? &test_vs_ : nullptr; }
  const DkShader* test_xenos_ps() const { return builtin_ready_ ? &test_ps_ : nullptr; }

  // Diagnostic isolation VS probes (read UBO 0, UBO 4, SSBO 0 const/dyn into RGB).
  const DkShader* diag_ubo0_vs() const { return builtin_ready_ ? &diag_ubo0_vs_ : nullptr; }
  const DkShader* diag_ubo4_vs() const { return builtin_ready_ ? &diag_ubo4_vs_ : nullptr; }
  const DkShader* diag_ssbo_c0_vs() const { return builtin_ready_ ? &diag_ssbo_c0_vs_ : nullptr; }
  const DkShader* diag_ssbo_dyn_vs() const { return builtin_ready_ ? &diag_ssbo_dyn_vs_ : nullptr; }

  uint32_t pack_entry_count() const { return static_cast<uint32_t>(entries_.size()); }
  uint32_t base_entry_count() const { return base_entry_count_; }
  uint32_t early_z_entry_count() const { return early_z_entry_count_; }
  uint32_t depth_alpha_entry_count() const { return depth_alpha_entry_count_; }
  uint32_t early_z_uns_entry_count() const { return early_z_uns_entry_count_; }
  uint32_t std_uns_entry_count() const { return std_uns_entry_count_; }
  uint32_t uploaded_count() const { return static_cast<uint32_t>(uploaded_.size()); }
  bool has_pack() const { return !entries_.empty(); }
  bool payload_in_ram() const { return !payload_ram_.empty(); }
  const std::vector<DkpkEntry>& entries() const { return entries_; }

 private:
  bool UploadRawDksh(const void* dksh_bytes, uint32_t dksh_size, DkShader* out_shader);

  Deko3dSlabPool* slab_pool_ = nullptr;
  bool builtin_ready_ = false;
  DkShader swap_vs_{};
  DkShader swap_ps_{};
  DkShader fsr_easu_ps_{};
  DkShader fsr_rcas_ps_{};
  DkShader resolve_copy_color_ps_{};
  DkShader resolve_copy_depth_ps_{};
  DkShader rect_list_gs_0_{};
  DkShader rect_list_gs_1_{};
  DkShader rect_list_gs_2_{};
  DkShader rect_list_gs_4_{};
  DkShader rect_list_gs_8_{};
  DkShader rect_list_gs_{};
  DkShader point_sprite_gs_0_{};
  DkShader point_sprite_gs_1_{};
  DkShader point_sprite_gs_4_{};
  DkShader point_sprite_gs_{};
  DkShader test_vs_{};
  DkShader test_ps_{};
  DkShader diag_ubo0_vs_{};
  DkShader diag_ubo4_vs_{};
  DkShader diag_ssbo_c0_vs_{};
  DkShader diag_ssbo_dyn_vs_{};

  struct ShaderStageKey {
    uint64_t hash = 0;
    uint8_t stage = 0;
    bool operator==(const ShaderStageKey& o) const {
      return hash == o.hash && stage == o.stage;
    }
  };
  struct ShaderStageKeyHash {
    size_t operator()(const ShaderStageKey& k) const {
      return static_cast<size_t>(k.hash ^ (uint64_t(k.stage) * 0x9E3779B97F4A7C15ULL));
    }
  };

  std::mutex mutex_;
  std::FILE* pack_file_ = nullptr;
  DkpkHeader header_{};
  uint32_t base_entry_count_ = 0;
  uint32_t early_z_entry_count_ = 0;
  uint32_t depth_alpha_entry_count_ = 0;
  uint32_t early_z_uns_entry_count_ = 0;
  uint32_t std_uns_entry_count_ = 0;
  std::vector<DkpkEntry> entries_;
  std::vector<DkpkSamplerBinding> bindings_;
  std::vector<uint8_t> payload_ram_;
  std::unordered_map<ShaderStageKey, LoadedDkShader, ShaderStageKeyHash> uploaded_;
};

}  // namespace fh1::deko3d
