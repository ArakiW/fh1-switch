// SPDX-License-Identifier: BSD-3-Clause
// deko3d_shader_pack.cpp -- Loads fh1_shaders.dkpk and built-in Maxwell shaders.

#include "deko3d_shader_pack.h"

#include <algorithm>
#include <cstring>

#include <switch.h>

#include <rex/logging.h>

#include "deko3d_builtin_shaders.h"

namespace fh1::deko3d {

Deko3dShaderPack::~Deko3dShaderPack() {
  Shutdown();
}

bool Deko3dShaderPack::UploadRawDksh(const void* dksh_bytes, uint32_t dksh_size,
                                     DkShader* out_shader) {
  if (!slab_pool_ || !dksh_bytes || dksh_size < 16 || !out_shader) return false;
  if (std::memcmp(dksh_bytes, "DKSH", 4) != 0) return false;

  CodeAlloc alloc = slab_pool_->UploadShaderCode(dksh_bytes, dksh_size);
  if (!alloc.valid()) {
    REXGPU_ERROR("Deko3dShaderPack: shader code heap full (need {} B)", dksh_size);
    return false;
  }

  DkShaderMaker sm;
  dkShaderMakerDefaults(&sm, alloc.mem_block, alloc.offset);
  dkShaderInitialize(out_shader, &sm);
  return true;
}

bool Deko3dShaderPack::Initialize(Deko3dSlabPool* slab_pool, const char* dkpk_path,
                                  bool preload_payload) {
  Shutdown();
  slab_pool_ = slab_pool;
  if (!slab_pool_) return false;

  // Upload built-in Swap Blit, 3D Resolve Copy, RectangleList/PointSprite GS,
  // and Test Xenos shaders.
  const bool ok_swap_vs = UploadRawDksh(kBuiltinSwapVsDksh, sizeof(kBuiltinSwapVsDksh), &swap_vs_);
  const bool ok_swap_ps = UploadRawDksh(kBuiltinSwapPsDksh, sizeof(kBuiltinSwapPsDksh), &swap_ps_);
  const bool ok_fsr_easu = UploadRawDksh(kBuiltinFsrEasuPsDksh, sizeof(kBuiltinFsrEasuPsDksh), &fsr_easu_ps_);
  const bool ok_fsr_rcas = UploadRawDksh(kBuiltinFsrRcasPsDksh, sizeof(kBuiltinFsrRcasPsDksh), &fsr_rcas_ps_);
  const bool ok_rc_col = UploadRawDksh(kBuiltinResolveCopyColorPsDksh,
                                       sizeof(kBuiltinResolveCopyColorPsDksh),
                                       &resolve_copy_color_ps_);
  const bool ok_rc_dep = UploadRawDksh(kBuiltinResolveCopyDepthPsDksh,
                                       sizeof(kBuiltinResolveCopyDepthPsDksh),
                                       &resolve_copy_depth_ps_);
  const bool ok_rect_gs0 = UploadRawDksh(kBuiltinRectListGs0Dksh,
                                         sizeof(kBuiltinRectListGs0Dksh),
                                         &rect_list_gs_0_);
  const bool ok_rect_gs1 = UploadRawDksh(kBuiltinRectListGs1Dksh,
                                         sizeof(kBuiltinRectListGs1Dksh),
                                         &rect_list_gs_1_);
  const bool ok_rect_gs2 = UploadRawDksh(kBuiltinRectListGs2Dksh,
                                         sizeof(kBuiltinRectListGs2Dksh),
                                         &rect_list_gs_2_);
  const bool ok_rect_gs4 = UploadRawDksh(kBuiltinRectListGs4Dksh,
                                         sizeof(kBuiltinRectListGs4Dksh),
                                         &rect_list_gs_4_);
  const bool ok_rect_gs8 = UploadRawDksh(kBuiltinRectListGs8Dksh,
                                         sizeof(kBuiltinRectListGs8Dksh),
                                         &rect_list_gs_8_);
  const bool ok_rect_gs = UploadRawDksh(kBuiltinRectListGsDksh,
                                        sizeof(kBuiltinRectListGsDksh),
                                        &rect_list_gs_);
  const bool ok_pt_gs0 = UploadRawDksh(kBuiltinPointSpriteGs0Dksh,
                                       sizeof(kBuiltinPointSpriteGs0Dksh),
                                       &point_sprite_gs_0_);
  const bool ok_pt_gs1 = UploadRawDksh(kBuiltinPointSpriteGs1Dksh,
                                       sizeof(kBuiltinPointSpriteGs1Dksh),
                                       &point_sprite_gs_1_);
  const bool ok_pt_gs4 = UploadRawDksh(kBuiltinPointSpriteGs4Dksh,
                                       sizeof(kBuiltinPointSpriteGs4Dksh),
                                       &point_sprite_gs_4_);
  const bool ok_pt_gs = UploadRawDksh(kBuiltinPointSpriteGsDksh,
                                      sizeof(kBuiltinPointSpriteGsDksh),
                                      &point_sprite_gs_);
  const bool ok_test_vs = UploadRawDksh(kBuiltinTestXenosVsDksh, sizeof(kBuiltinTestXenosVsDksh), &test_vs_);
  const bool ok_test_ps = UploadRawDksh(kBuiltinTestXenosPsDksh, sizeof(kBuiltinTestXenosPsDksh), &test_ps_);
  const bool ok_d_ubo0 = UploadRawDksh(kBuiltinDiagUbo0VsDksh, sizeof(kBuiltinDiagUbo0VsDksh), &diag_ubo0_vs_);
  const bool ok_d_ubo4 = UploadRawDksh(kBuiltinDiagUbo4VsDksh, sizeof(kBuiltinDiagUbo4VsDksh), &diag_ubo4_vs_);
  const bool ok_d_ss0  = UploadRawDksh(kBuiltinDiagSsboC0VsDksh, sizeof(kBuiltinDiagSsboC0VsDksh), &diag_ssbo_c0_vs_);
  const bool ok_d_ss1  = UploadRawDksh(kBuiltinDiagSsboDynVsDksh, sizeof(kBuiltinDiagSsboDynVsDksh), &diag_ssbo_dyn_vs_);
  builtin_ready_ = ok_swap_vs && ok_swap_ps && ok_fsr_easu && ok_fsr_rcas && ok_rc_col && ok_rc_dep &&
                   ok_rect_gs0 && ok_rect_gs1 && ok_rect_gs2 && ok_rect_gs4 &&
                   ok_rect_gs8 && ok_rect_gs &&
                   ok_pt_gs0 && ok_pt_gs1 && ok_pt_gs4 && ok_pt_gs &&
                   ok_test_vs && ok_test_ps &&
                   ok_d_ubo0 && ok_d_ubo4 && ok_d_ss0 && ok_d_ss1;
  if (!builtin_ready_) {
    REXGPU_ERROR("Deko3dShaderPack: failed to upload built-in shaders");
    return false;
  }

  const bool nso_mode = envIsNso();
  const char* candidates[4] = {
      dkpk_path,
      nso_mode ? "romfs:/fh1_shaders.dkpk" : "sdmc:/switch/fh1/fh1_shaders.dkpk",
      nso_mode ? "sdmc:/switch/fh1/fh1_shaders.dkpk" : "romfs:/fh1_shaders.dkpk",
      "sdmc:/fh1_shaders.dkpk",
  };
  for (const char* p : candidates) {
    if (!p || !*p) continue;
    std::FILE* f = std::fopen(p, "rb");
    if (!f) continue;

    DkpkHeader hdr{};
    if (std::fread(&hdr, 1, sizeof(hdr), f) != sizeof(hdr) ||
        std::memcmp(hdr.magic, kDkpkMagic, 8) != 0 ||
        hdr.version != kDkpkVersion ||
        hdr.entry_count == 0 || hdr.entry_count > 65536u) {
      REXGPU_WARN("Deko3dShaderPack: invalid header in {}", p);
      std::fclose(f);
      continue;
    }

    entries_.resize(hdr.entry_count);
    std::fseek(f, static_cast<long>(hdr.entries_offset), SEEK_SET);
    if (std::fread(entries_.data(), sizeof(DkpkEntry), hdr.entry_count, f) != hdr.entry_count) {
      entries_.clear();
      std::fclose(f);
      continue;
    }

    if (hdr.binding_count > 0 && hdr.binding_count <= 524288u) {
      bindings_.resize(hdr.binding_count);
      std::fseek(f, static_cast<long>(hdr.bindings_offset), SEEK_SET);
      if (std::fread(bindings_.data(), sizeof(DkpkSamplerBinding), hdr.binding_count, f) !=
          hdr.binding_count) {
        entries_.clear();
        bindings_.clear();
        std::fclose(f);
        continue;
      }
    }

    header_ = hdr;
    pack_file_ = f;
    base_entry_count_ = 0;
    early_z_entry_count_ = 0;
    depth_alpha_entry_count_ = 0;
    early_z_uns_entry_count_ = 0;
    std_uns_entry_count_ = 0;
    for (const auto& e : entries_) {
      if (e.stage == kDkpkStageVertex || e.stage == kDkpkStagePixel) ++base_entry_count_;
      else if (e.stage == kDkpkStagePixelEarlyZ) ++early_z_entry_count_;
      else if (e.stage == kDkpkStagePixelDepthAlpha) ++depth_alpha_entry_count_;
      else if (e.stage == kDkpkStagePixelEarlyZUnsigned) ++early_z_uns_entry_count_;
      else if (e.stage == kDkpkStagePixelUnsigned) ++std_uns_entry_count_;
    }

    // Preload the Maxwell .dksh payload sequentially into RAM on full gameplay
    // runs so streaming new shaders while driving costs ~3 us memcpy instead of
    // ~1 ms random SDMC FAT32 fseek/fread IPC stalls!
    constexpr uint64_t kMaxPreloadBytes = 256ULL * 1024ULL * 1024ULL;
    if (preload_payload && hdr.payload_size > 0 && hdr.payload_size <= kMaxPreloadBytes) {
      bool preloaded = false;
      try {
        payload_ram_.resize(static_cast<size_t>(hdr.payload_size));
        if (std::fseek(f, static_cast<long>(hdr.payload_offset), SEEK_SET) == 0) {
          size_t done = 0;
          const size_t total = static_cast<size_t>(hdr.payload_size);
          while (done < total) {
            const size_t chunk = std::min<size_t>(total - done, 4u * 1024u * 1024u);
            const size_t n = std::fread(payload_ram_.data() + done, 1, chunk, f);
            if (n == 0) break;
            done += n;
          }
          preloaded = (done == total);
        }
      } catch (const std::bad_alloc&) {
        preloaded = false;
      }
      if (preloaded) {
        std::fclose(pack_file_);
        pack_file_ = nullptr;
      } else {
        payload_ram_.clear();
        payload_ram_.shrink_to_fit();
      }
    }

    REXGPU_INFO("Deko3dShaderPack: loaded {} ({} shaders, {} sampler bindings, {} KiB payload, ram_preload={})",
                p, hdr.entry_count, hdr.binding_count, hdr.payload_size / 1024u,
                payload_ram_.empty() ? 0 : 1);
    break;
  }

  return true;
}

void Deko3dShaderPack::Shutdown() {
  std::lock_guard<std::mutex> lock(mutex_);
  if (pack_file_) {
    std::fclose(pack_file_);
    pack_file_ = nullptr;
  }
  uploaded_.clear();
  entries_.clear();
  bindings_.clear();
  payload_ram_.clear();
  payload_ram_.shrink_to_fit();
  base_entry_count_ = 0;
  early_z_entry_count_ = 0;
  depth_alpha_entry_count_ = 0;
  early_z_uns_entry_count_ = 0;
  std_uns_entry_count_ = 0;
  builtin_ready_ = false;
  slab_pool_ = nullptr;
}

const LoadedDkShader* Deko3dShaderPack::FindOrUpload(uint8_t stage, uint64_t ucode_hash) {
  std::lock_guard<std::mutex> lock(mutex_);
  if ((!pack_file_ && payload_ram_.empty()) || entries_.empty()) return nullptr;
  const ShaderStageKey key{ucode_hash, stage};
  auto it = uploaded_.find(key);
  if (it != uploaded_.end()) {
    return it->second.valid ? &it->second : nullptr;
  }

  // Binary search sorted (stage, ucode_hash) table.
  auto cmp = [](const DkpkEntry& a, const DkpkEntry& b) {
    if (a.stage != b.stage) return a.stage < b.stage;
    return a.ucode_hash < b.ucode_hash;
  };
  DkpkEntry needle{};
  needle.stage = stage;
  needle.ucode_hash = ucode_hash;
  auto lb = std::lower_bound(entries_.begin(), entries_.end(), needle, cmp);
  if (lb == entries_.end() || lb->stage != stage || lb->ucode_hash != ucode_hash) {
    // Cache miss sentinel to avoid repeating binary search + log spam.
    LoadedDkShader miss{};
    miss.valid = false;
    uploaded_.emplace(key, miss);
    return nullptr;
  }

  const DkpkEntry& entry = *lb;
  if (entry.dksh_size < 16 || entry.dksh_size > (2u * 1024u * 1024u)) {
    LoadedDkShader miss{};
    miss.valid = false;
    uploaded_.emplace(key, miss);
    return nullptr;
  }

  const void* dksh_src = nullptr;
  std::vector<uint8_t> dksh_buf;
  if (!payload_ram_.empty()) {
    if (static_cast<uint64_t>(entry.dksh_offset) + entry.dksh_size > payload_ram_.size()) {
      LoadedDkShader miss{};
      miss.valid = false;
      uploaded_.emplace(key, miss);
      return nullptr;
    }
    dksh_src = payload_ram_.data() + entry.dksh_offset;
  } else {
    dksh_buf.resize(entry.dksh_size);
    const long file_off = static_cast<long>(header_.payload_offset + entry.dksh_offset);
    if (std::fseek(pack_file_, file_off, SEEK_SET) != 0 ||
        std::fread(dksh_buf.data(), 1, entry.dksh_size, pack_file_) != entry.dksh_size) {
      LoadedDkShader miss{};
      miss.valid = false;
      uploaded_.emplace(key, miss);
      return nullptr;
    }
    dksh_src = dksh_buf.data();
  }

  LoadedDkShader loaded{};
  if (!UploadRawDksh(dksh_src, entry.dksh_size, &loaded.shader)) {
    loaded.valid = false;
    uploaded_.emplace(key, loaded);
    return nullptr;
  }
  loaded.entry = entry;
  if (entry.sampler_binding_count > 0 &&
      entry.sampler_binding_first + entry.sampler_binding_count <= bindings_.size()) {
    loaded.bindings = bindings_.data() + entry.sampler_binding_first;
    loaded.binding_count = entry.sampler_binding_count;
  }
  loaded.valid = true;
  auto [ins_it, _] = uploaded_.emplace(key, loaded);
  return &ins_it->second;
}

}  // namespace fh1::deko3d
