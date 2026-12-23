// SPDX-License-Identifier: BSD-3-Clause
// fh1_corpus_to_dkpk.cpp -- Offline FH1 Xenos -> SPIR-V -> GLSL 460 -> Maxwell DKSH
// shader compiler & packer for Nintendo Switch deko3d.
//
// Reads upstream pinyon-shift corpus.blob ("FH1C") produced by
// tools/extract-fh1-shader-corpus.py, translates every shader via ShiftGlue's
// SpirvShaderTranslator, lowers SPIR-V to OpenGL 4.60 GLSL via SPIRV-Cross
// with deterministic deko3d UBO/SSBO/combined-sampler bindings + std140-aligned
// Deko3dSystemConstants offsets (from deko3d_shader_abi.h), compiles to native
// Maxwell .dksh binaries in parallel using devkitPro uam.exe, and writes a
// sorted binary fh1_shaders.dkpk pack.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <xxhash.h>

#include <rex/cvar.h>
#include <rex/graphics/pipeline/shader/spirv.h>
#include <rex/graphics/pipeline/shader/spirv_translator.h>
#include <rex/graphics/xenos.h>
#include <rex/string/buffer.h>

#include "deko3d_shader_abi.h"

namespace fh1::deko3d {
struct RawTexBinding {
  uint8_t fetch_constant;
  uint8_t dimension;
  uint8_t is_signed;
};
struct RawSmpBinding {
  uint8_t fetch_constant;
  uint8_t mag_filter;
  uint8_t min_filter;
  uint8_t mip_filter;
  uint8_t aniso_filter;
};
bool ConvertSpirvToDeko3dGlsl460(
    const uint32_t* spv_words,
    size_t spv_word_count,
    const std::vector<RawTexBinding>& tex_bindings,
    const std::vector<RawSmpBinding>& smp_bindings,
    std::string& glsl_out,
    uint32_t& ubo_mask_out,
    uint32_t& flags_out,
    std::vector<DkpkSamplerBinding>& combined_out,
    std::string& error_out);
std::string MakeDepthAlphaGlsl(std::string glsl);
std::string MakeUnsignedSignsGlsl(std::string glsl);
bool OptimizeFh1ZeroVelocityPostPass(std::string& glsl, uint64_t ucode_hash);
bool OptimizeFh1PostFxaaFastPath(std::string& glsl, uint64_t ucode_hash);
}  // namespace fh1::deko3d

namespace fs = std::filesystem;
using namespace fh1::deko3d;

namespace {

#pragma pack(push, 1)
struct CorpusHeader {
  char magic[4];
  uint32_t version;
  uint32_t count;
};
struct CorpusRecord {
  uint8_t stage;  // 0 = vertex, 1 = pixel
  uint8_t interpolator_count;
  uint16_t reserved;
  uint32_t byte_length;
};
#pragma pack(pop)

struct InputShader {
  uint32_t index = 0;
  uint8_t stage = 0;
  uint8_t interpolator_count = 0;
  uint8_t param_gen_enable = 0;
  uint8_t param_gen_interpolator = 0;
  uint64_t ucode_hash = 0;
  std::vector<uint8_t> ucode_bytes;
};

struct CompiledShader {
  bool ok = false;
  std::string error;
  DkpkEntry entry{};
  std::vector<DkpkSamplerBinding> bindings;
  std::vector<uint8_t> dksh;
  std::string glsl_sample;
};

bool RunProcess(const std::string& cmdline, std::string& stderr_out) {
#ifdef _WIN32
  SECURITY_ATTRIBUTES sa{};
  sa.nLength = sizeof(sa);
  sa.bInheritHandle = TRUE;
  HANDLE rd = nullptr, wr = nullptr;
  if (!CreatePipe(&rd, &wr, &sa, 0)) {
    stderr_out = "CreatePipe failed";
    return false;
  }
  SetHandleInformation(rd, HANDLE_FLAG_INHERIT, 0);

  STARTUPINFOA si{};
  si.cb = sizeof(si);
  si.dwFlags = STARTF_USESTDHANDLES;
  si.hStdOutput = wr;
  si.hStdError = wr;
  si.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

  PROCESS_INFORMATION pi{};
  std::string mutable_cmd = cmdline;
  BOOL created = CreateProcessA(nullptr, mutable_cmd.data(), nullptr, nullptr, TRUE,
                                CREATE_NO_WINDOW, nullptr, nullptr, &si, &pi);
  CloseHandle(wr);
  if (!created) {
    CloseHandle(rd);
    stderr_out = "CreateProcess failed";
    return false;
  }

  char buf[1024];
  DWORD nread = 0;
  while (ReadFile(rd, buf, sizeof(buf), &nread, nullptr) && nread > 0) {
    stderr_out.append(buf, nread);
  }
  CloseHandle(rd);

  WaitForSingleObject(pi.hProcess, INFINITE);
  DWORD exit_code = 1;
  GetExitCodeProcess(pi.hProcess, &exit_code);
  CloseHandle(pi.hThread);
  CloseHandle(pi.hProcess);
  return exit_code == 0;
#else
  int rc = std::system(cmdline.c_str());
  return rc == 0;
#endif
}

bool CompileGlslToDksh(const std::string& glsl,
                       bool is_vertex,
                       const fs::path& uam_path,
                       const fs::path& temp_dir,
                       const std::string& tag,
                       std::vector<uint8_t>& dksh_out,
                       std::string& err_out) {
  dksh_out.clear();
  const fs::path glsl_file = temp_dir / (tag + (is_vertex ? ".vert" : ".frag"));
  const fs::path dksh_file = temp_dir / (tag + ".dksh");
  {
    std::ofstream ofs(glsl_file, std::ios::binary | std::ios::trunc);
    ofs.write(glsl.data(), static_cast<std::streamsize>(glsl.size()));
    if (!ofs) {
      err_out = "write_glsl_failed";
      return false;
    }
  }

  const std::string stage_arg = is_vertex ? "vert" : "frag";
  const std::string cmd = "\"" + uam_path.string() + "\" -s " + stage_arg +
                          " -o \"" + dksh_file.string() + "\" \"" + glsl_file.string() + "\"";
  std::string uam_err;
  const bool uam_ok = RunProcess(cmd, uam_err);
  std::error_code ec;
  fs::remove(glsl_file, ec);
  if (!uam_ok) {
    fs::remove(dksh_file, ec);
    if (uam_err.size() > 240) uam_err.resize(240);
    for (char& c : uam_err) {
      if (c == '\r' || c == '\n') c = ' ';
    }
    err_out = "uam_failed: " + uam_err;
    return false;
  }

  {
    std::ifstream ifs(dksh_file, std::ios::binary | std::ios::ate);
    if (!ifs) {
      err_out = "read_dksh_failed";
      return false;
    }
    const auto sz = ifs.tellg();
    ifs.seekg(0, std::ios::beg);
    dksh_out.resize(static_cast<size_t>(sz));
    if (sz > 0) ifs.read(reinterpret_cast<char*>(dksh_out.data()), sz);
  }
  fs::remove(dksh_file, ec);

  if (dksh_out.size() < 16 || std::memcmp(dksh_out.data(), "DKSH", 4) != 0) {
    err_out = "bad_dksh_magic";
    dksh_out.clear();
    return false;
  }
  return true;
}

bool CompileSingleShader(const InputShader& in,
                         const fs::path& uam_path,
                         const fs::path& temp_dir,
                         bool keep_glsl_sample,
                         bool verbose,
                         CompiledShader& out,
                         CompiledShader* out_early_z = nullptr,
                         CompiledShader* out_depth_alpha = nullptr,
                         CompiledShader* out_early_z_uns = nullptr,
                         CompiledShader* out_std_uns = nullptr) {
  using namespace rex::graphics;
  const auto xenos_stage =
      (in.stage == 0) ? xenos::ShaderType::kVertex : xenos::ShaderType::kPixel;
  if (in.ucode_bytes.empty() || (in.ucode_bytes.size() % 4) != 0) {
    out.error = "bad_ucode_size";
    return false;
  }

  SpirvShader shader(
      xenos_stage, in.ucode_hash,
      reinterpret_cast<const uint32_t*>(in.ucode_bytes.data()),
      in.ucode_bytes.size() / 4, std::endian::big);

  if (verbose) std::cerr << "  [1] AnalyzeUcode\n" << std::flush;
  rex::string::StringBuffer disasm_buf;
  shader.AnalyzeUcode(disasm_buf);
  if (!shader.is_ucode_analyzed()) {
    out.error = "analyze_failed";
    return false;
  }
  if (verbose) {
    std::cerr << "  [2] TranslateAnalyzedShader (memexport=" << int(shader.memexport_eM_written())
              << " kills=" << shader.kills_pixels()
              << " writes_depth=" << shader.writes_depth()
              << " reg_bound=" << shader.register_static_address_bound()
              << " dyn_reg=" << shader.uses_register_dynamic_addressing()
              << " labels=" << shader.label_addresses().size()
              << ")\n" << shader.ucode_disassembly() << "\n" << std::flush;
  }

  SpirvShaderTranslator::Features features(false);
  features.spirv_version = spv::Spv_1_0;
  features.max_storage_buffer_range = 512u * 1024u * 1024u;
  features.full_draw_index_uint32 = true;
  features.vertex_pipeline_stores_and_atomics = true;
  features.fragment_stores_and_atomics = true;
  features.clip_distance = true;
  features.cull_distance = false;
  // Pass 21: Hardware Maxwell TIC component swizzling (zero shader swizzle branches!).
  features.image_view_format_swizzle = true;
  features.signed_zero_inf_nan_preserve_float32 = false;
  features.denorm_flush_to_zero_float32 = false;
  features.rounding_mode_rte_float32 = false;
  features.fragment_shader_sample_interlock = false;
  features.demote_to_helper_invocation = false;
  features.sample_rate_shading = false;
  features.quad_operations_fragment = false;
  features.bindless_textures = false;
  // Pass 21: Native Maxwell 1-cycle implicit-LOD 2D texture sampling (TEX.B)
  // across ALL 2D pixel fetches instead of 9-insn exp2 + dFdx/dFdy + half-rate TEX.D!
  features.implicit_lod_2d = true;
  features.implicit_lod_2d_uniform = true;
  features.shared_memory_texel_buffer = false;

  SpirvShaderTranslator translator(features, false, false, false, 1, 1);

  SpirvShaderTranslator::Modification mod(0);
  uint32_t interp_mask = 0;
  if (in.stage == 0) {
    // Always emit a DENSE interpolator_mask (0..max_ic-1) so xe_out_interpolator_k
    // ALWAYS sits at GLSL layout(location = k), guaranteeing 1-to-1 matching with
    // every PS and with our built-in RectangleList/PointSprite Geometry Shaders!
    uint32_t highest_written = 0;
    const uint32_t wmask = shader.writes_interpolators() & 0xFFFFu;
    for (uint32_t bit = 0; bit < 16u; ++bit) {
      if (wmask & (1u << bit)) highest_written = bit + 1u;
    }
    const uint32_t cnt = std::min<uint32_t>(
        std::max<uint32_t>(highest_written, in.interpolator_count), 16u);
    interp_mask = (cnt >= 16u) ? 0xFFFFu : ((cnt > 0u) ? ((1u << cnt) - 1u) : 0u);
    mod.vertex.interpolator_mask = interp_mask & 0xFFFFu;
    mod.vertex.dynamic_addressable_register_count =
        shader.GetDynamicAddressableRegisterCount(63);
    mod.vertex.host_vertex_shader_type = Shader::HostVertexShaderType::kVertex;
  } else {
    const uint32_t cnt = std::min<uint32_t>(in.interpolator_count, 16u);
    interp_mask = (cnt >= 16u) ? 0xFFFFu : ((cnt > 0u) ? ((1u << cnt) - 1u) : 0u);
    mod.pixel.interpolator_mask = interp_mask & 0xFFFFu;
    mod.pixel.dynamic_addressable_register_count =
        shader.GetDynamicAddressableRegisterCount(63);
    if (in.param_gen_enable) {
      mod.pixel.param_gen_enable = 1;
      mod.pixel.param_gen_interpolator = in.param_gen_interpolator & 0xFu;
    }
    mod.pixel.depth_stencil_mode =
        SpirvShaderTranslator::Modification::DepthStencilMode::kNoModifiers;
  }

  Shader::Translation* translation = shader.GetOrCreateTranslation(mod.value);
  if (!translation) {
    out.error = "create_translation_failed";
    return false;
  }
  if (!translator.TranslateAnalyzedShader(*translation) || !translation->is_valid()) {
    out.error = "spirv_translate_failed";
    return false;
  }

  const auto& spv_bytes = translation->translated_binary();
  if (spv_bytes.empty() || (spv_bytes.size() % 4) != 0) {
    out.error = "empty_spirv";
    return false;
  }

  std::vector<uint32_t> spv_words(spv_bytes.size() / 4);
  std::memcpy(spv_words.data(), spv_bytes.data(), spv_bytes.size());

  const auto& tex_bindings = shader.GetTextureBindingsAfterTranslation();
  const auto& smp_bindings = shader.GetSamplerBindingsAfterTranslation();

  std::vector<RawTexBinding> raw_tex;
  raw_tex.reserve(tex_bindings.size());
  for (const auto& tb : tex_bindings) {
    raw_tex.push_back(RawTexBinding{
        static_cast<uint8_t>(tb.fetch_constant),
        static_cast<uint8_t>(tb.dimension),
        static_cast<uint8_t>(tb.is_signed),
    });
  }
  std::vector<RawSmpBinding> raw_smp;
  raw_smp.reserve(smp_bindings.size());
  for (const auto& sb : smp_bindings) {
    raw_smp.push_back(RawSmpBinding{
        static_cast<uint8_t>(sb.fetch_constant),
        static_cast<uint8_t>(sb.mag_filter),
        static_cast<uint8_t>(sb.min_filter),
        static_cast<uint8_t>(sb.mip_filter),
        static_cast<uint8_t>(sb.aniso_filter),
    });
  }

  std::string glsl;
  uint32_t ubo_mask = 0;
  uint32_t flags = 0;
  std::vector<DkpkSamplerBinding> combined_bindings;
  if (verbose) std::cerr << "  [3] ConvertSpirvToDeko3dGlsl460 (spv_words=" << spv_words.size() << ")\n" << std::flush;
  if (!ConvertSpirvToDeko3dGlsl460(
          spv_words.data(), spv_words.size(), raw_tex, raw_smp,
          glsl, ubo_mask, flags, combined_bindings, out.error)) {
    if (out.error.empty()) out.error = "empty_glsl";
    return false;
  }
  if (in.stage == 1) {
    if (OptimizeFh1ZeroVelocityPostPass(glsl, in.ucode_hash)) {
      std::cout << "[Pass25] Zero-velocity 1-tap fast path applied to PS_std 0x"
                << std::hex << in.ucode_hash << std::dec << "\n" << std::flush;
    }
    if (OptimizeFh1PostFxaaFastPath(glsl, in.ucode_hash)) {
      std::cout << "[Pass28] Warp-uniform SkipPostFxaa fast path applied to PS_std 0x"
                << std::hex << in.ucode_hash << std::dec << "\n" << std::flush;
    }
  }
  if (verbose) std::cerr << "  [4] uam (glsl=" << glsl.size() << "B)\n" << std::flush;

  if (!CompileGlslToDksh(glsl, in.stage == 0, uam_path, temp_dir,
                         std::to_string(in.index) + "_std", out.dksh, out.error)) {
    if (keep_glsl_sample) out.glsl_sample = glsl;
    return false;
  }

  auto populate_entry = [&](CompiledShader& dst, const SpirvShader& sh,
                            uint8_t out_stage, uint32_t u_mask, uint32_t base_flags,
                            std::vector<DkpkSamplerBinding> binds) {
    const auto& cmap = sh.constant_register_map();
    dst.entry.ucode_hash = in.ucode_hash;
    for (int b = 0; b < 4; ++b) dst.entry.float_bitmap[b] = cmap.float_bitmap[b];
    for (int b = 0; b < 3; ++b) dst.entry.vertex_fetch_bitmap[b] = cmap.vertex_fetch_bitmap[b];
    dst.entry.stage = out_stage;
    dst.entry.interpolator_count = in.interpolator_count;
    dst.entry.sampler_binding_count = static_cast<uint16_t>(binds.size());
    dst.entry.dksh_size = static_cast<uint32_t>(dst.dksh.size());
    dst.entry.ubo_mask = u_mask;
    dst.entry.used_texture_mask = sh.GetUsedTextureMaskAfterTranslation();
    dst.entry.float_const_count = cmap.float_count;
    uint32_t full_flags = base_flags;
    if (sh.kills_pixels()) full_flags |= kDkpkFlagKillsPixels;
    if (sh.writes_depth()) full_flags |= kDkpkFlagWritesDepth;
    if (cmap.float_dynamic_addressing) full_flags |= kDkpkFlagFloatDynamic;
    if (in.stage == 1) {
      uint32_t rt_mask = 0;
      for (uint32_t rt = 0; rt < 4; ++rt) {
        if (sh.writes_color_target(rt)) rt_mask |= (1u << rt);
      }
      full_flags |= (rt_mask << kDkpkFlagColorTargetShift);
      if (in.param_gen_enable) {
        full_flags |= kDkpkFlagParamGenEnabled |
                      ((static_cast<uint32_t>(in.param_gen_interpolator) & 0xFu)
                       << kDkpkFlagParamGenIdxShift);
      }
    }
    dst.entry.flags = full_flags;
    dst.entry._pad0 = 0;
    dst.bindings = std::move(binds);
    dst.ok = true;
  };

  populate_entry(out, shader, in.stage, ubo_mask, flags, combined_bindings);

  // Pass 22 Variant A: Hardware Early-Z + ZCULL PS (kEarlyHint, layout(early_fragment_tests) in;
  // zero runtime alpha-test discard; sets Maxwell SPH KILLS_PIXELS = 0 so Tegra X1 hardware
  // rejects 60-80% of occluded pixels after FH1's Z-prepass before launching PS warps!).
  if (in.stage == 1 && out_early_z && shader.implicit_early_z_write_allowed() &&
      !shader.memexport_eM_written()) {
    SpirvShader shader_ez(
        xenos_stage, in.ucode_hash,
        reinterpret_cast<const uint32_t*>(in.ucode_bytes.data()),
        in.ucode_bytes.size() / 4, std::endian::big);
    rex::string::StringBuffer ez_disasm;
    shader_ez.AnalyzeUcode(ez_disasm);
    if (shader_ez.is_ucode_analyzed()) {
      SpirvShaderTranslator translator_ez(features, false, false, false, 1, 1);
      auto mod_ez = mod;
      mod_ez.pixel.depth_stencil_mode =
          SpirvShaderTranslator::Modification::DepthStencilMode::kEarlyHint;
      Shader::Translation* tr_ez = shader_ez.GetOrCreateTranslation(mod_ez.value);
      if (tr_ez && translator_ez.TranslateAnalyzedShader(*tr_ez) && tr_ez->is_valid() &&
          !tr_ez->translated_binary().empty() && (tr_ez->translated_binary().size() % 4) == 0) {
        const auto& ez_spv = tr_ez->translated_binary();
        std::vector<uint32_t> ez_words(ez_spv.size() / 4);
        std::memcpy(ez_words.data(), ez_spv.data(), ez_spv.size());
        std::vector<RawTexBinding> ez_rt;
        for (const auto& tb : shader_ez.GetTextureBindingsAfterTranslation()) {
          ez_rt.push_back(RawTexBinding{
              static_cast<uint8_t>(tb.fetch_constant),
              static_cast<uint8_t>(tb.dimension),
              static_cast<uint8_t>(tb.is_signed),
          });
        }
        std::vector<RawSmpBinding> ez_rs;
        for (const auto& sb : shader_ez.GetSamplerBindingsAfterTranslation()) {
          ez_rs.push_back(RawSmpBinding{
              static_cast<uint8_t>(sb.fetch_constant),
              static_cast<uint8_t>(sb.mag_filter),
              static_cast<uint8_t>(sb.min_filter),
              static_cast<uint8_t>(sb.mip_filter),
              static_cast<uint8_t>(sb.aniso_filter),
          });
        }
        std::string ez_glsl, ez_err;
        uint32_t ez_ubo = 0, ez_flags = 0;
        std::vector<DkpkSamplerBinding> ez_binds;
        if (ConvertSpirvToDeko3dGlsl460(ez_words.data(), ez_words.size(), ez_rt, ez_rs,
                                        ez_glsl, ez_ubo, ez_flags, ez_binds, ez_err)) {
          if (OptimizeFh1ZeroVelocityPostPass(ez_glsl, in.ucode_hash)) {
            std::cout << "[Pass25] Zero-velocity 1-tap fast path applied to PS_EZ 0x"
                      << std::hex << in.ucode_hash << std::dec << "\n" << std::flush;
          }
          if (OptimizeFh1PostFxaaFastPath(ez_glsl, in.ucode_hash)) {
            std::cout << "[Pass28] Warp-uniform SkipPostFxaa fast path applied to PS_EZ 0x"
                      << std::hex << in.ucode_hash << std::dec << "\n" << std::flush;
          }
          if (CompileGlslToDksh(ez_glsl, false, uam_path, temp_dir,
                                std::to_string(in.index) + "_ez", out_early_z->dksh, ez_err)) {
            populate_entry(*out_early_z, shader_ez, kDkpkStagePixelEarlyZ, ez_ubo, ez_flags,
                           std::move(ez_binds));
            // Pass 23 Variant C: All-Unsigned Early-Z PS (stage 4).
            if (out_early_z_uns && out_early_z->entry.used_texture_mask != 0) {
              const std::string ezu_glsl = MakeUnsignedSignsGlsl(ez_glsl);
              std::string ezu_err;
              if (!ezu_glsl.empty() &&
                  CompileGlslToDksh(ezu_glsl, false, uam_path, temp_dir,
                                    std::to_string(in.index) + "_ezu",
                                    out_early_z_uns->dksh, ezu_err) &&
                  out_early_z_uns->dksh.size() < out_early_z->dksh.size()) {
                populate_entry(*out_early_z_uns, shader_ez, kDkpkStagePixelEarlyZUnsigned,
                               ez_ubo, ez_flags, out_early_z->bindings);
              } else {
                out_early_z_uns->dksh.clear();
                out_early_z_uns->ok = false;
              }
            }
          }
        }
      }
    }
  }

  // Pass 23 Variant D: All-Unsigned Standard PS (stage 5).
  if (in.stage == 1 && out_std_uns && out.entry.used_texture_mask != 0 &&
      !shader.memexport_eM_written()) {
    const std::string su_glsl = MakeUnsignedSignsGlsl(glsl);
    std::string su_err;
    if (!su_glsl.empty() &&
        CompileGlslToDksh(su_glsl, false, uam_path, temp_dir,
                          std::to_string(in.index) + "_su",
                          out_std_uns->dksh, su_err) &&
        out_std_uns->dksh.size() < out.dksh.size()) {
      populate_entry(*out_std_uns, shader, kDkpkStagePixelUnsigned, ubo_mask, flags,
                     out.bindings);
    } else {
      out_std_uns->dksh.clear();
      out_std_uns->ok = false;
    }
  }

  // Pass 22 Variant B: Color-stripped Alpha-Only Z-Prepass PS (uam/nv50_ir dead-code-eliminates
  // all RGB lighting, normal maps, reflection cubemaps, and shadow sampling when color_mask == 0!).
  if (in.stage == 1 && out_depth_alpha && shader.writes_color_target(0) &&
      !shader.writes_depth() && !shader.memexport_eM_written()) {
    const std::string da_glsl = MakeDepthAlphaGlsl(glsl);
    std::string da_err;
    if (!da_glsl.empty() &&
        CompileGlslToDksh(da_glsl, false, uam_path, temp_dir,
                          std::to_string(in.index) + "_da", out_depth_alpha->dksh, da_err) &&
        out_depth_alpha->dksh.size() < out.dksh.size()) {
      populate_entry(*out_depth_alpha, shader, kDkpkStagePixelDepthAlpha, ubo_mask, flags,
                     out.bindings);
    } else {
      out_depth_alpha->dksh.clear();
      out_depth_alpha->ok = false;
    }
  }

  if (keep_glsl_sample) out.glsl_sample = std::move(glsl);
  return true;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 4) {
    std::cerr << "Usage: fh1_corpus_to_dkpk <corpus.blob> <uam.exe> <output.dkpk> "
                 "[--threads N] [--limit N] [--sample-dir DIR]\n";
    return 2;
  }

  const fs::path corpus_path = argv[1];
  const fs::path uam_path = argv[2];
  const fs::path output_path = argv[3];
  uint32_t num_threads = std::max(1u, std::thread::hardware_concurrency());
  uint32_t limit = 0;
  fs::path sample_dir;

  bool verbose = false;
  uint32_t start_idx = 0;

  for (int i = 4; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--threads" && i + 1 < argc) {
      num_threads = std::max(1u, static_cast<uint32_t>(std::stoul(argv[++i])));
    } else if (arg == "--limit" && i + 1 < argc) {
      limit = static_cast<uint32_t>(std::stoul(argv[++i]));
    } else if (arg == "--start" && i + 1 < argc) {
      start_idx = static_cast<uint32_t>(std::stoul(argv[++i]));
    } else if (arg == "--verbose") {
      verbose = true;
    } else if (arg == "--sample-dir" && i + 1 < argc) {
      sample_dir = argv[++i];
    }
  }

  // Configure optimal Tegra X1 / deko3d SpirvShaderTranslator flags.
  rex::cvar::SetFlagByName("spirv_ieee_vertex_math", "true");
  rex::cvar::SetFlagByName("spirv_fast_pixel_math", "true");
  rex::cvar::SetFlagByName("spirv_specialize_texture_signs", "false");
  rex::cvar::SetFlagByName("spirv_implicit_lod_2d", "true");

  // Load corpus.blob.
  std::ifstream ifs(corpus_path, std::ios::binary);
  if (!ifs) {
    std::cerr << "Failed to open corpus: " << corpus_path << "\n";
    return 1;
  }
  CorpusHeader hdr{};
  ifs.read(reinterpret_cast<char*>(&hdr), sizeof(hdr));
  if (!ifs || std::memcmp(hdr.magic, "FH1C", 4) != 0 || hdr.version != 1) {
    std::cerr << "Invalid corpus.blob header\n";
    return 1;
  }

  const uint32_t count = (limit > 0 && limit < hdr.count) ? limit : hdr.count;
  std::vector<InputShader> inputs;
  inputs.reserve(count);
  for (uint32_t i = 0; i < count; ++i) {
    CorpusRecord rec{};
    ifs.read(reinterpret_cast<char*>(&rec), sizeof(rec));
    if (!ifs) {
      std::cerr << "Truncated corpus at record " << i << "\n";
      return 1;
    }
    InputShader in;
    in.index = i;
    in.stage = rec.stage;
    in.interpolator_count = rec.interpolator_count;
    if (rec.reserved & 0x8000u) {
      in.param_gen_enable = static_cast<uint8_t>((rec.reserved >> 4) & 1u);
      in.param_gen_interpolator = static_cast<uint8_t>(rec.reserved & 0xFu);
    }
    in.ucode_bytes.resize(rec.byte_length);
    if (rec.byte_length > 0) {
      ifs.read(reinterpret_cast<char*>(in.ucode_bytes.data()), rec.byte_length);
    }
    in.ucode_hash = XXH3_64bits(in.ucode_bytes.data(), in.ucode_bytes.size());
    inputs.push_back(std::move(in));
  }

  const auto t0 = std::chrono::steady_clock::now();
  std::cout << "Loaded " << inputs.size() << " shaders from " << corpus_path
            << " (threads=" << num_threads << ")\n" << std::flush;

  const fs::path temp_dir = output_path.parent_path() / "_dkpk_tmp";
  std::error_code ec;
  fs::create_directories(temp_dir, ec);
  if (!sample_dir.empty()) {
    fs::create_directories(sample_dir, ec);
  }

  std::vector<CompiledShader> results(inputs.size());
  std::vector<CompiledShader> results_ez(inputs.size());
  std::vector<CompiledShader> results_da(inputs.size());
  std::vector<CompiledShader> results_ez_uns(inputs.size());
  std::vector<CompiledShader> results_std_uns(inputs.size());
  std::atomic<uint32_t> next_idx{0};
  std::atomic<uint32_t> done_cnt{0};
  std::atomic<uint32_t> ok_cnt{0};
  std::atomic<uint32_t> fail_cnt{0};
  std::mutex log_mtx;

  auto worker = [&]() {
    for (;;) {
      const uint32_t i = next_idx.fetch_add(1, std::memory_order_relaxed);
      if (i >= inputs.size()) break;
      if (i < start_idx) {
        done_cnt.fetch_add(1, std::memory_order_relaxed);
        continue;
      }
      if (verbose) {
        std::lock_guard lock(log_mtx);
        std::cerr << "START idx=" << i << " stage=" << int(inputs[i].stage)
                  << " interp=" << int(inputs[i].interpolator_count)
                  << " bytes=" << inputs[i].ucode_bytes.size() << "\n" << std::flush;
      }
      const bool keep_sample = (!sample_dir.empty() && (i < 12 || (inputs[i].stage == 0 && i < 6500)));
      bool ok = CompileSingleShader(inputs[i], uam_path, temp_dir, keep_sample, verbose,
                                    results[i], &results_ez[i], &results_da[i],
                                    &results_ez_uns[i], &results_std_uns[i]);
      if (ok) {
        ok_cnt.fetch_add(1, std::memory_order_relaxed);
      } else {
        fail_cnt.fetch_add(1, std::memory_order_relaxed);
      }
      const uint32_t done = done_cnt.fetch_add(1, std::memory_order_relaxed) + 1;
      if (done % 500 == 0 || done == inputs.size()) {
        const double sec = std::chrono::duration<double>(
            std::chrono::steady_clock::now() - t0).count();
        std::lock_guard lock(log_mtx);
        std::cout << "[" << done << "/" << inputs.size() << "] ok=" << ok_cnt.load()
                  << " fail=" << fail_cnt.load() << " (" << sec << "s)\n" << std::flush;
      }
    }
  };

  std::vector<std::thread> threads;
  threads.reserve(num_threads);
  for (uint32_t t = 0; t < num_threads; ++t) {
    threads.emplace_back(worker);
  }
  for (auto& th : threads) th.join();
  fs::remove_all(temp_dir, ec);

  // Dump samples & collect all compiled shader entries (VS, PS, PS_EarlyZ, PS_DepthAlpha).
  std::unordered_map<std::string, uint32_t> err_hist;
  std::vector<CompiledShader*> all_ok;
  all_ok.reserve(ok_cnt.load() + 5000);
  for (uint32_t i = 0; i < results.size(); ++i) {
    if (!sample_dir.empty() && !results[i].glsl_sample.empty()) {
      const std::string fname = std::to_string(i) + "_" +
          (inputs[i].stage == 0 ? "vs" : "ps") + (results[i].ok ? "_ok.glsl" : "_fail.glsl");
      std::ofstream sf(sample_dir / fname, std::ios::binary | std::ios::trunc);
      sf.write(results[i].glsl_sample.data(),
               static_cast<std::streamsize>(results[i].glsl_sample.size()));
    }
    if (results[i].ok) {
      all_ok.push_back(&results[i]);
      if (results_ez[i].ok) all_ok.push_back(&results_ez[i]);
      if (results_da[i].ok) all_ok.push_back(&results_da[i]);
      if (results_ez_uns[i].ok) all_ok.push_back(&results_ez_uns[i]);
      if (results_std_uns[i].ok) all_ok.push_back(&results_std_uns[i]);
    } else {
      std::string key = results[i].error;
      if (key.size() > 96) key.resize(96);
      err_hist[key]++;
    }
  }

  // Deduplicate & sort by (stage, ucode_hash).
  std::sort(all_ok.begin(), all_ok.end(), [](const CompiledShader* a, const CompiledShader* b) {
    if (a->entry.stage != b->entry.stage) return a->entry.stage < b->entry.stage;
    return a->entry.ucode_hash < b->entry.ucode_hash;
  });
  std::vector<CompiledShader*> unique_ok;
  unique_ok.reserve(all_ok.size());
  for (CompiledShader* r : all_ok) {
    if (!unique_ok.empty()) {
      const auto& prev = unique_ok.back()->entry;
      const auto& cur = r->entry;
      if (prev.stage == cur.stage && prev.ucode_hash == cur.ucode_hash) continue;
    }
    unique_ok.push_back(r);
  }

  // Assemble fh1_shaders.dkpk!
  std::vector<DkpkEntry> entries;
  std::vector<DkpkSamplerBinding> all_bindings;
  std::vector<uint8_t> payload;
  entries.reserve(unique_ok.size());

  uint32_t vs_ok = 0, ps_ok = 0, ez_ok = 0, da_ok = 0, ezu_ok = 0, su_ok = 0;
  uint32_t max_samplers = 0;
  for (CompiledShader* r : unique_ok) {
    if (r->entry.stage == kDkpkStageVertex) ++vs_ok;
    else if (r->entry.stage == kDkpkStagePixel) ++ps_ok;
    else if (r->entry.stage == kDkpkStagePixelEarlyZ) ++ez_ok;
    else if (r->entry.stage == kDkpkStagePixelDepthAlpha) ++da_ok;
    else if (r->entry.stage == kDkpkStagePixelEarlyZUnsigned) ++ezu_ok;
    else if (r->entry.stage == kDkpkStagePixelUnsigned) ++su_ok;
    if (r->bindings.size() > max_samplers) max_samplers = static_cast<uint32_t>(r->bindings.size());
    while (payload.size() % 16 != 0) payload.push_back(0);
    DkpkEntry e = r->entry;
    e.sampler_binding_first = static_cast<uint32_t>(all_bindings.size());
    e.dksh_offset = static_cast<uint32_t>(payload.size());
    entries.push_back(e);
    all_bindings.insert(all_bindings.end(), r->bindings.begin(), r->bindings.end());
    payload.insert(payload.end(), r->dksh.begin(), r->dksh.end());
  }

  DkpkHeader out_hdr{};
  std::memcpy(out_hdr.magic, kDkpkMagic, 8);
  out_hdr.version = kDkpkVersion;
  out_hdr.entry_count = static_cast<uint32_t>(entries.size());
  out_hdr.binding_count = static_cast<uint32_t>(all_bindings.size());
  out_hdr.entries_offset = sizeof(DkpkHeader);
  out_hdr.bindings_offset = out_hdr.entries_offset +
      static_cast<uint32_t>(entries.size() * sizeof(DkpkEntry));
  uint32_t raw_payload_off = out_hdr.bindings_offset +
      static_cast<uint32_t>(all_bindings.size() * sizeof(DkpkSamplerBinding));
  out_hdr.payload_offset = (raw_payload_off + 15u) & ~15u;
  out_hdr.payload_size = payload.size();

  fs::create_directories(output_path.parent_path(), ec);
  std::ofstream ofs(output_path, std::ios::binary | std::ios::trunc);
  ofs.write(reinterpret_cast<const char*>(&out_hdr), sizeof(out_hdr));
  if (!entries.empty()) {
    ofs.write(reinterpret_cast<const char*>(entries.data()),
              static_cast<std::streamsize>(entries.size() * sizeof(DkpkEntry)));
  }
  if (!all_bindings.empty()) {
    ofs.write(reinterpret_cast<const char*>(all_bindings.data()),
              static_cast<std::streamsize>(all_bindings.size() * sizeof(DkpkSamplerBinding)));
  }
  const uint32_t pad = out_hdr.payload_offset - raw_payload_off;
  if (pad > 0) {
    char zeros[16] = {};
    ofs.write(zeros, pad);
  }
  if (!payload.empty()) {
    ofs.write(reinterpret_cast<const char*>(payload.data()),
              static_cast<std::streamsize>(payload.size()));
  }
  ofs.close();

  const double total_sec = std::chrono::duration<double>(
      std::chrono::steady_clock::now() - t0).count();
  std::cout << "=== DKPK BUILD SUMMARY ===\n"
            << "Output: " << output_path << " (" << (out_hdr.payload_offset + payload.size()) << " bytes)\n"
            << "Total input: " << inputs.size()
            << " | OK: " << entries.size()
            << " (VS=" << vs_ok << ", PS=" << ps_ok
            << ", PS_EZ=" << ez_ok << ", PS_DA=" << da_ok
            << ", PS_EZ_U=" << ezu_ok << ", PS_U=" << su_ok << ")"
            << " | Fail: " << fail_cnt.load()
            << " | MaxCombinedSamplers: " << max_samplers
            << " | Time: " << total_sec << "s\n";
  if (!err_hist.empty()) {
    std::cout << "Failure histogram (top 10):\n";
    std::vector<std::pair<uint32_t, std::string>> sorted_err;
    for (const auto& [k, v] : err_hist) sorted_err.emplace_back(v, k);
    std::sort(sorted_err.begin(), sorted_err.end(),
              [](const auto& a, const auto& b) { return a.first > b.first; });
    for (size_t i = 0; i < std::min<size_t>(10, sorted_err.size()); ++i) {
      std::cout << "  " << sorted_err[i].first << "x  " << sorted_err[i].second << "\n";
    }
  }
  return entries.empty() ? 1 : 0;
}
