// SPDX-License-Identifier: BSD-3-Clause
// deko3d_shader_abi.h -- Shared ABI between offline fh1_corpus_to_dkpk shader
// compiler and runtime Switch Deko3dCommandProcessor.
//
// Guarantees byte-identical std140 UBO layouts, deterministic UBO/SSBO/sampler
// binding slots, and the binary fh1_shaders.dkpk pack container format.

#pragma once

#include <cstddef>
#include <cstdint>

namespace fh1::deko3d {

// ============================================================================
// Deterministic Binding Slots (per-stage deko3d namespaces)
// ============================================================================
// In deko3d / GLSL 460:
//   - Uniform buffers (dkCmdBufBindUniformBuffer) have their own slot namespace.
//   - Storage buffers (dkCmdBufBindStorageBuffer) have their own slot namespace.
//   - Combined textures/samplers (dkCmdBufBindTextures) have their own slot namespace.
static constexpr uint32_t kUboSystemConstants = 0;
static constexpr uint32_t kUboFloatVertex     = 1;
static constexpr uint32_t kUboFloatPixel      = 2;
static constexpr uint32_t kUboBoolLoop        = 3;
static constexpr uint32_t kUboFetch           = 4;
static constexpr uint32_t kUboCount           = 5;

static constexpr uint32_t kSsboSharedMemory   = 0;

static constexpr uint32_t kMaxCombinedSamplersPerStage = 32;

// Exact bit positions matching rex::graphics::SpirvShaderTranslator::kSysFlag_*
// (verified against shiftglue-sdk spirv_translator.h:112-207).
static constexpr uint32_t kSysFlag_XYDividedByW          = 1u << 8;
static constexpr uint32_t kSysFlag_ZDividedByW           = 1u << 9;
static constexpr uint32_t kSysFlag_WNotReciprocal        = 1u << 10;
static constexpr uint32_t kSysFlag_PrimitivePolygonal    = 1u << 11;
static constexpr uint32_t kSysFlag_PrimitiveLine         = 1u << 12;
static constexpr uint32_t kSysFlag_MsaaSamples_Shift     = 13u;
static constexpr uint32_t kSysFlag_DepthFloat24          = 1u << 15;
static constexpr uint32_t kSysFlag_AlphaPassIfLess_Shift = 16u;
static constexpr uint32_t kSysFlag_ConvertColor0ToGamma  = 1u << 19;
// Pass 28: Host-only flag in unused bit 31 (SpirvShaderTranslator::kSysFlag_Count == 30).
// When set (deko3d_fxaa == false), FH1's 1280x720 built-in 9-tap FXAA Console pass
// (0x64AEAE9314A0118B) takes a warp-uniform 1-tap center-pixel fast path while keeping
// exact exp_adjust, color_exp_bias, and eb=-2 resolve precision (toggled live via L+R+Right).
static constexpr uint32_t kSysFlag_SkipPostFxaa          = 1u << 31;
// Pass 31: Host-only flag in unused bit 30. When set (disable_bloom=true &
// deko3d_skip_dead_bloom=true), FinalComposite (0x614588022744BF6B & 0xFCC1E477D4363AF8)
// skips the dead 320x192 bloom texture fetch via a warp-uniform branch (saving 1.84M
// fullscreen texture fetches/frame).
static constexpr uint32_t kSysFlag_SkipBloomFetch        = 1u << 30;

// ============================================================================
// std140-Compliant XeSystemConstants (UBO binding 0)
// ============================================================================
// Matches every field of rex::graphics::SpirvShaderTranslator::SystemConstants,
// re-aligned strictly to GLSL std140 rules so uam.exe compiles without
// GL_EXT_scalar_block_layout and zero offset drift can occur.
struct alignas(16) Deko3dSystemConstants {
  uint32_t flags = 0;                                // 0
  uint32_t vertex_index_load_address = 0;            // 4
  uint32_t vertex_index_endian = 0;                  // 8
  uint32_t line_loop_closing_index = 0;              // 12

  int32_t  vertex_base_index = 0;                    // 16
  uint32_t vertex_index_reset = 0xFFFFFFFFu;         // 20
  uint32_t compute_memexport_vertex_count = 0;       // 24
  uint32_t _pad0 = 0;                                // 28

  float    user_clip_planes[6][4] = {};              // 32 .. 128

  uint32_t vertex_index_min = 0;                     // 128
  uint32_t vertex_index_max = 0xFFFFFFFFu;           // 132
  uint32_t _pad1[2] = {};                            // 136 .. 144

  float    ndc_scale[3] = {1.0f, 1.0f, 1.0f};        // 144 .. 156
  float    point_vertex_diameter_min = 1.0f;         // 156 .. 160

  float    ndc_offset[3] = {0.0f, 0.0f, 0.0f};       // 160 .. 172
  float    point_vertex_diameter_max = 1.0f;         // 172 .. 176

  float    point_constant_diameter[2] = {1.0f, 1.0f};             // 176 .. 184
  float    point_screen_diameter_to_ndc_radius[2] = {0.0f, 0.0f}; // 184 .. 192

  uint32_t textures_resolution_scaled = 0;           // 192
  uint32_t _pad2[3] = {};                            // 196 .. 208

  uint32_t texture_swizzled_signs[8] = {};           // 208 .. 240 (uvec4[2])
  uint32_t texture_swizzles[16] = {};                // 240 .. 304 (uvec4[4])

  float    alpha_test_reference = 0.0f;              // 304
  uint32_t alpha_to_mask = 0;                        // 308
  uint32_t edram_32bpp_tile_pitch_dwords_scaled = 0; // 312
  uint32_t edram_depth_base_dwords_scaled = 0;       // 316

  float    color_exp_bias[4] = {1.0f, 1.0f, 1.0f, 1.0f}; // 320 .. 336

  float    edram_poly_offset_front_scale = 0.0f;     // 336
  float    edram_poly_offset_back_scale = 0.0f;      // 340
  float    edram_poly_offset_front_offset = 0.0f;    // 344
  float    edram_poly_offset_back_offset = 0.0f;     // 348

  uint32_t edram_stencil_front[2] = {};              // 352 .. 360 (uvec2)
  uint32_t edram_stencil_back[2] = {};               // 360 .. 368 (uvec2)

  uint32_t edram_rt_base_dwords_scaled[4] = {};      // 368 .. 384 (uvec4)
  uint32_t edram_rt_format_flags[4] = {};            // 384 .. 400 (uvec4)
  uint32_t edram_rt_blend_factors_ops[4] = {};       // 400 .. 416 (uvec4)
  uint32_t edram_rt_keep_mask[8] = {};               // 416 .. 448 (uvec4[2])
  float    edram_rt_clamp[4][4] = {};                // 448 .. 512 (vec4[4])
  float    edram_blend_constant[4] = {};             // 512 .. 528 (vec4)

  uint32_t object_slot = 0;                          // 528
  int32_t  object_row_offset = 0;                    // 532
  float    tessellation_factor_range_min = 1.0f;     // 536
  float    tessellation_factor_range_max = 1.0f;     // 540
};

static_assert(offsetof(Deko3dSystemConstants, user_clip_planes) == 32);
static_assert(offsetof(Deko3dSystemConstants, vertex_index_min) == 128);
static_assert(offsetof(Deko3dSystemConstants, ndc_scale) == 144);
static_assert(offsetof(Deko3dSystemConstants, ndc_offset) == 160);
static_assert(offsetof(Deko3dSystemConstants, point_constant_diameter) == 176);
static_assert(offsetof(Deko3dSystemConstants, texture_swizzled_signs) == 208);
static_assert(offsetof(Deko3dSystemConstants, texture_swizzles) == 240);
static_assert(offsetof(Deko3dSystemConstants, color_exp_bias) == 320);
static_assert(offsetof(Deko3dSystemConstants, edram_stencil_front) == 352);
static_assert(offsetof(Deko3dSystemConstants, edram_rt_base_dwords_scaled) == 368);
static_assert(offsetof(Deko3dSystemConstants, edram_rt_keep_mask) == 416);
static_assert(offsetof(Deko3dSystemConstants, edram_rt_clamp) == 448);
static_assert(offsetof(Deko3dSystemConstants, edram_blend_constant) == 512);
static_assert(sizeof(Deko3dSystemConstants) == 544);

// Helper returning the exact std140 byte offset for a XeSystemConstants member
// name (returns UINT32_MAX if unknown). Used by fh1_corpus_to_dkpk to patch
// SPIR-V DecorationOffset before SPIRV-Cross emits GLSL 460.
inline uint32_t LookupSystemConstantStd140Offset(const char* name) {
  struct Entry { const char* n; uint32_t off; };
  static constexpr Entry kTable[] = {
      {"flags", offsetof(Deko3dSystemConstants, flags)},
      {"vertex_index_load_address", offsetof(Deko3dSystemConstants, vertex_index_load_address)},
      {"vertex_index_endian", offsetof(Deko3dSystemConstants, vertex_index_endian)},
      {"line_loop_closing_index", offsetof(Deko3dSystemConstants, line_loop_closing_index)},
      {"vertex_base_index", offsetof(Deko3dSystemConstants, vertex_base_index)},
      {"vertex_index_reset", offsetof(Deko3dSystemConstants, vertex_index_reset)},
      {"compute_memexport_vertex_count", offsetof(Deko3dSystemConstants, compute_memexport_vertex_count)},
      {"user_clip_planes", offsetof(Deko3dSystemConstants, user_clip_planes)},
      {"ndc_scale", offsetof(Deko3dSystemConstants, ndc_scale)},
      {"point_vertex_diameter_min", offsetof(Deko3dSystemConstants, point_vertex_diameter_min)},
      {"ndc_offset", offsetof(Deko3dSystemConstants, ndc_offset)},
      {"point_vertex_diameter_max", offsetof(Deko3dSystemConstants, point_vertex_diameter_max)},
      {"point_constant_diameter", offsetof(Deko3dSystemConstants, point_constant_diameter)},
      {"point_screen_diameter_to_ndc_radius", offsetof(Deko3dSystemConstants, point_screen_diameter_to_ndc_radius)},
      {"textures_resolution_scaled", offsetof(Deko3dSystemConstants, textures_resolution_scaled)},
      {"alpha_to_mask", offsetof(Deko3dSystemConstants, alpha_to_mask)},
      {"edram_32bpp_tile_pitch_dwords_scaled", offsetof(Deko3dSystemConstants, edram_32bpp_tile_pitch_dwords_scaled)},
      {"edram_depth_base_dwords_scaled", offsetof(Deko3dSystemConstants, edram_depth_base_dwords_scaled)},
      {"texture_swizzled_signs", offsetof(Deko3dSystemConstants, texture_swizzled_signs)},
      {"texture_swizzles", offsetof(Deko3dSystemConstants, texture_swizzles)},
      {"alpha_test_reference", offsetof(Deko3dSystemConstants, alpha_test_reference)},
      {"vertex_index_min", offsetof(Deko3dSystemConstants, vertex_index_min)},
      {"vertex_index_max", offsetof(Deko3dSystemConstants, vertex_index_max)},
      {"tessellation_factor_range_min", offsetof(Deko3dSystemConstants, tessellation_factor_range_min)},
      {"color_exp_bias", offsetof(Deko3dSystemConstants, color_exp_bias)},
      {"edram_poly_offset_front_scale", offsetof(Deko3dSystemConstants, edram_poly_offset_front_scale)},
      {"edram_poly_offset_back_scale", offsetof(Deko3dSystemConstants, edram_poly_offset_back_scale)},
      {"edram_poly_offset_front_offset", offsetof(Deko3dSystemConstants, edram_poly_offset_front_offset)},
      {"edram_poly_offset_back_offset", offsetof(Deko3dSystemConstants, edram_poly_offset_back_offset)},
      {"edram_stencil_front", offsetof(Deko3dSystemConstants, edram_stencil_front)},
      {"edram_stencil_back", offsetof(Deko3dSystemConstants, edram_stencil_back)},
      {"edram_rt_base_dwords_scaled", offsetof(Deko3dSystemConstants, edram_rt_base_dwords_scaled)},
      {"edram_rt_format_flags", offsetof(Deko3dSystemConstants, edram_rt_format_flags)},
      {"edram_rt_blend_factors_ops", offsetof(Deko3dSystemConstants, edram_rt_blend_factors_ops)},
      {"edram_rt_keep_mask", offsetof(Deko3dSystemConstants, edram_rt_keep_mask)},
      {"edram_rt_clamp", offsetof(Deko3dSystemConstants, edram_rt_clamp)},
      {"edram_blend_constant", offsetof(Deko3dSystemConstants, edram_blend_constant)},
      {"tessellation_factor_range_max", offsetof(Deko3dSystemConstants, tessellation_factor_range_max)},
      {"object_slot", offsetof(Deko3dSystemConstants, object_slot)},
      {"object_row_offset", offsetof(Deko3dSystemConstants, object_row_offset)},
  };
  if (!name) return UINT32_MAX;
  for (const auto& e : kTable) {
    const char* a = name;
    const char* b = e.n;
    while (*a && *a == *b) { ++a; ++b; }
    if (*a == '\0' && *b == '\0') return e.off;
  }
  return UINT32_MAX;
}

// ============================================================================
// Binary fh1_shaders.dkpk Pack Format (v2)
// ============================================================================
static constexpr char     kDkpkMagic[8] = {'F', 'H', '1', 'D', 'K', 'P', 'K', '\0'};
static constexpr uint32_t kDkpkVersion  = 2;

static constexpr uint8_t  kDkpkStageVertex                = 0;
static constexpr uint8_t  kDkpkStagePixel                 = 1;
static constexpr uint8_t  kDkpkStagePixelEarlyZ           = 2;  // kEarlyHint: layout(early_fragment_tests) in; zero discard (KILLS_PIXELS=0)
static constexpr uint8_t  kDkpkStagePixelDepthAlpha       = 3;  // color-stripped alpha-test Z-prepass PS (RGB PBR DCE'd by uam)
static constexpr uint8_t  kDkpkStagePixelEarlyZUnsigned   = 4;  // Pass 23: PS_EarlyZ with all texture_swizzled_signs folded to 0u (all-unsigned)
static constexpr uint8_t  kDkpkStagePixelUnsigned         = 5;  // Pass 23: PS_std with all texture_swizzled_signs folded to 0u (all-unsigned)

static constexpr uint32_t kDkpkFlagUsesSharedMemory = 1u << 0;
static constexpr uint32_t kDkpkFlagKillsPixels      = 1u << 1;
static constexpr uint32_t kDkpkFlagWritesDepth      = 1u << 2;
static constexpr uint32_t kDkpkFlagFloatDynamic     = 1u << 3;
static constexpr uint32_t kDkpkFlagColorTargetShift = 4;   // 4 bits: RT0..RT3 mask
static constexpr uint32_t kDkpkFlagColorTargetMask  = 0xFu << kDkpkFlagColorTargetShift;
static constexpr uint32_t kDkpkFlagParamGenEnabled  = 1u << 8;
static constexpr uint32_t kDkpkFlagParamGenIdxShift = 12;  // 4 bits: 0..15

struct DkpkHeader {
  char     magic[8];
  uint32_t version;
  uint32_t entry_count;
  uint32_t binding_count;
  uint32_t entries_offset;
  uint32_t bindings_offset;
  uint32_t payload_offset;
  uint64_t payload_size;
};
static_assert(sizeof(DkpkHeader) == 40);

// Sorted by (stage, ucode_hash) for O(log N) lookup.
struct DkpkEntry {
  uint64_t ucode_hash;
  uint64_t float_bitmap[4];        // Exact SpirvShaderTranslator packed float-constant bitmap
  uint32_t vertex_fetch_bitmap[3]; // 96-bit mask of vertex fetch slots actually read by VS
  uint8_t  stage;
  uint8_t  interpolator_count;
  uint16_t sampler_binding_count;
  uint32_t sampler_binding_first;
  uint32_t dksh_offset;            // relative to payload_offset
  uint32_t dksh_size;
  uint32_t ubo_mask;
  uint32_t used_texture_mask;
  uint32_t float_const_count;
  uint32_t flags;
  uint32_t _pad0;
};
static_assert(sizeof(DkpkEntry) == 88);

struct DkpkSamplerBinding {
  uint8_t  slot;            // deko3d stage texture binding slot
  uint8_t  fetch_constant;  // Xenos texture fetch constant 0..31
  uint8_t  dimension;       // xenos::FetchOpDimension (0=1D,1=2D/Stacked,2=3D,3=Cube)
  uint8_t  is_signed;       // 0/1
  uint8_t  mag_filter;
  uint8_t  min_filter;
  uint8_t  mip_filter;
  uint8_t  aniso_filter;
};
static_assert(sizeof(DkpkSamplerBinding) == 8);

}  // namespace fh1::deko3d
