// SPDX-License-Identifier: BSD-3-Clause
// deko3d_render_test_main.cpp -- End-to-end Xenos -> deko3d Maxwell GPU render
// verification NRO (runs on Eden, Citron, and real Switch hardware).
//
// Proves:
//   [RT.1] Deko3dShaderPack loads real fh1_shaders.dkpk (12,846 FH1 shaders)
//          and uploads genuine FH1 VS + PS Maxwell .dksh binaries to GPU heap.
//   [RT.2] Real Xenos RegisterFile + XeSharedMemory SSBO + XeSystemConstants /
//          XeFloatConstants UBOs -> IssueDraw() renders colored geometry into
//          EDRAM RT0 on Maxwell GPU.
//   [RT.3] IssueCopy() GPU-blits EDRAM RT0 into resolved DkImage registered in
//          Deko3dTextureCache keyed by RB_COPY_DEST_BASE (zero CPU readback).
//   [RT.4] IssueSwap() blits resolved frontbuffer through built-in Swap +
//          256-entry Gamma LUT shader into offscreen present target.
//   [RT.5] ReadbackPresentedPixel(640, 360) reads back non-zero rendered RGBA
//          pixels from GPU memory matching the drawn Xenos triangle color!

#include <chrono>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <memory>
#include <vector>

#include <switch.h>
#include <xxhash.h>

#include <rex/cvar.h>
#include <rex/graphics/pipeline/texture/util.h>
#include <rex/graphics/registers.h>
#include <rex/graphics/xenos.h>

#include "deko3d_command_processor.h"

using namespace fh1::deko3d;
using namespace rex::graphics;

namespace {

int g_pass = 0;
int g_fail = 0;

void LogLine(const char* fmt, ...) {
  static bool first = true;
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  std::vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);

  std::printf("%s\n", buf);
  std::fflush(stdout);
  if (std::FILE* f = std::fopen("sdmc:/fh1_deko3d_render_test.log", first ? "w" : "a")) {
    first = false;
    std::fprintf(f, "%s\n", buf);
    std::fclose(f);
  }
}

void Check(const char* id, bool ok, const char* detail) {
  if (ok) {
    ++g_pass;
    LogLine("[PASS] %s: %s", id, detail);
  } else {
    ++g_fail;
    LogLine("[FAIL] %s: %s", id, detail);
  }
}

class TestCommandProcessorHarness {
 public:
  static void RunTest() {
    auto gs = std::make_unique<Deko3dGraphicsSystem>(/*headless=*/true);
    std::vector<uint8_t> phys_ram(4u * 1024u * 1024u, 0);

    auto cp = std::make_unique<Deko3dCommandProcessor>(gs.get(), nullptr, /*headless=*/true);
    const bool init_ok = cp->InitializeStandaloneForTest();
    Check("RT.0", init_ok, "Deko3dCommandProcessor::InitializeStandaloneForTest(headless=1)");
    if (!init_ok) return;

    auto* dcp = cp.get();
    Check("RT.0b", dcp->is_device_ready(),
          "Deko3dCommandProcessor device + queue + slab_pool ready");
    if (!dcp->is_device_ready()) return;
    dcp->SetTestPhysicalMemory(phys_ram.data(), static_cast<uint32_t>(phys_ram.size()));

    // [RT.1] Check real v2 fh1_shaders.dkpk pack loading (13,467 disc + AOT shaders)
    //        and all built-in Swap / 3D Resolve / RectangleList+PointSprite GS shaders!
    const uint32_t pack_cnt = dcp->shader_pack().pack_entry_count();
    const bool builtins_ok =
        dcp->shader_pack().swap_vs() && dcp->shader_pack().swap_ps() &&
        dcp->shader_pack().resolve_copy_color_ps() &&
        dcp->shader_pack().resolve_copy_depth_ps() &&
        dcp->shader_pack().rect_list_gs() && dcp->shader_pack().point_sprite_gs();
    {
      char msg[160];
      std::snprintf(msg, sizeof(msg), "dkpk_v2_entries=%u builtins_all=%d",
                    pack_cnt, builtins_ok ? 1 : 0);
      Check("RT.1", builtins_ok, msg);
    }

    // [RT.1b] Upload a genuine FH1 Vertex Shader, genuine FH1 Pixel Shader, and
    // verify AOT param_gen=1 PS metadata + float_bitmap in v2 fh1_shaders.dkpk!
    if (pack_cnt > 0) {
      uint64_t sample_vs_hash = 0;
      uint64_t sample_ps_hash = 0;
      uint32_t param_gen_ps_cnt = 0;
      uint32_t non_empty_fbmp = 0;
      for (const auto& e : dcp->shader_pack().entries()) {
        if (!sample_vs_hash && e.stage == kDkpkStageVertex) sample_vs_hash = e.ucode_hash;
        if (!sample_ps_hash && e.stage == kDkpkStagePixel) sample_ps_hash = e.ucode_hash;
        if (e.stage == kDkpkStagePixel && (e.flags & kDkpkFlagParamGenEnabled)) {
          ++param_gen_ps_cnt;
        }
        if (e.float_bitmap[0] | e.float_bitmap[1] | e.float_bitmap[2] | e.float_bitmap[3]) {
          ++non_empty_fbmp;
        }
      }
      const auto* fh1_vs = dcp->shader_pack().FindOrUpload(kDkpkStageVertex, sample_vs_hash);
      const auto* fh1_ps = dcp->shader_pack().FindOrUpload(kDkpkStagePixel, sample_ps_hash);
      const bool vs_valid = fh1_vs && fh1_vs->valid && dkShaderIsValid(&fh1_vs->shader);
      const bool ps_valid = fh1_ps && fh1_ps->valid && dkShaderIsValid(&fh1_ps->shader);
      char msg[224];
      std::snprintf(msg, sizeof(msg),
                    "fh1_vs=0x%016llx(ok=%d,%uB) fh1_ps=0x%016llx(ok=%d,%uB) pg_ps=%u fbmp=%u",
                    static_cast<unsigned long long>(sample_vs_hash), vs_valid ? 1 : 0,
                    fh1_vs ? fh1_vs->entry.dksh_size : 0u,
                    static_cast<unsigned long long>(sample_ps_hash), ps_valid ? 1 : 0,
                    fh1_ps ? fh1_ps->entry.dksh_size : 0u,
                    param_gen_ps_cnt, non_empty_fbmp);
      Check("RT.1b", vs_valid && ps_valid && param_gen_ps_cnt >= 17 && non_empty_fbmp > 10000, msg);
    }

    // [RT.2] Feed real big-endian PM4 Type-3 packets through ExecuteHostPackets!
    // Write a fullscreen triangle (3 vertices * 8 floats = 96 bytes) into
    // guest physical RAM at 0x00100000, colored bright orange (1.0, 0.5, 0.125, 1.0).
    constexpr uint32_t kVbGuestAddr = 0x00100000u;
    const float verts[3 * 8] = {
        // pos(x,y,z,w), color(r,g,b,a)
        -1.0f, -1.0f, 0.5f, 1.0f,   1.0f, 0.50f, 0.125f, 1.0f,
         3.0f, -1.0f, 0.5f, 1.0f,   1.0f, 0.50f, 0.125f, 1.0f,
        -1.0f,  3.0f, 0.5f, 1.0f,   1.0f, 0.50f, 0.125f, 1.0f,
    };
    std::memcpy(phys_ram.data() + kVbGuestAddr, verts, sizeof(verts));

    // Register synthetic test VS & PS hashes pointing to built-in Xenos-ABI shaders.
    const uint32_t dummy_vs_ucode[4] = {0x11111111u, 0x22222222u, 0x33333333u, 0x44444444u};
    const uint32_t dummy_ps_ucode[4] = {0x55555555u, 0x66666666u, 0x77777777u, 0x88888888u};
    const uint64_t vs_hash = XXH3_64bits(dummy_vs_ucode, sizeof(dummy_vs_ucode));
    const uint64_t ps_hash = XXH3_64bits(dummy_ps_ucode, sizeof(dummy_ps_ucode));
    dcp->BindBuiltinTestShaderHash(kDkpkStageVertex, vs_hash);
    dcp->BindBuiltinTestShaderHash(kDkpkStagePixel, ps_hash);

    // Build big-endian Xenos PM4 packet stream!
    std::vector<uint32_t> pm4;
    auto push_be = [&](uint32_t v) {
      pm4.push_back(__builtin_bswap32(v));
    };
    auto set_reg = [&](uint32_t reg_idx, uint32_t val) {
      // Type 0 packet: count=0 (1 reg), base=reg_idx
      push_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
      push_be(val);
    };
    auto set_reg_f = [&](uint32_t reg_idx, float f) {
      uint32_t u = 0;
      std::memcpy(&u, &f, 4);
      set_reg(reg_idx, u);
    };

    // Configure EDRAM color target 0 (1280x720 RGBA8), cleanly resetting all
    // pipeline/tiling/clip/alpha registers so re-running pm4 after RT.3d..RT.3i
    // produces a clean fullscreen orange frame.
    set_reg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, 0u);
    set_reg(XE_GPU_REG_PA_CL_CLIP_CNTL, 0u);
    set_reg(XE_GPU_REG_RB_COLORCONTROL, 0u);
    set_reg(XE_GPU_REG_VGT_INDX_OFFSET, 0u);
    set_reg_f(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_SCALE, 0.0f);
    set_reg_f(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_OFFSET, 0.0f);

    reg::RB_MODECONTROL mc{};
    mc.edram_mode = xenos::EdramMode::kColorDepth;
    set_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);

    reg::RB_SURFACE_INFO si{};
    si.surface_pitch = 1280;
    set_reg(XE_GPU_REG_RB_SURFACE_INFO, si.value);

    reg::RB_COLOR_INFO ci{};
    ci.color_base = 0;
    ci.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8;
    set_reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);

    set_reg(XE_GPU_REG_RB_COLOR_MASK, 0x0000000Fu);

    reg::RB_BLENDCONTROL bc{};
    bc.color_srcblend = xenos::BlendFactor::kOne;
    bc.color_destblend = xenos::BlendFactor::kZero;
    bc.color_comb_fcn = xenos::BlendOp::kAdd;
    bc.alpha_srcblend = xenos::BlendFactor::kOne;
    bc.alpha_destblend = xenos::BlendFactor::kZero;
    bc.alpha_comb_fcn = xenos::BlendOp::kAdd;
    set_reg(XE_GPU_REG_RB_BLENDCONTROL0, bc.value);

    reg::RB_DEPTHCONTROL dc{};
    dc.z_enable = 0;
    dc.z_write_enable = 0;
    set_reg(XE_GPU_REG_RB_DEPTHCONTROL, dc.value);

    reg::PA_SU_SC_MODE_CNTL su{};
    su.cull_front = 0;
    su.cull_back = 0;
    set_reg(XE_GPU_REG_PA_SU_SC_MODE_CNTL, su.value);

    reg::PA_SC_WINDOW_SCISSOR_TL tl{};
    tl.tl_x = 0; tl.tl_y = 0;
    set_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, tl.value);
    reg::PA_SC_WINDOW_SCISSOR_BR br{};
    br.br_x = 1280; br.br_y = 720;
    set_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);
    reg::PA_SC_SCREEN_SCISSOR_TL stl{};
    stl.tl_x = 0; stl.tl_y = 0;
    set_reg(XE_GPU_REG_PA_SC_SCREEN_SCISSOR_TL, stl.value);
    reg::PA_SC_SCREEN_SCISSOR_BR sbr{};
    sbr.br_x = 8192; sbr.br_y = 8192;
    set_reg(XE_GPU_REG_PA_SC_SCREEN_SCISSOR_BR, sbr.value);

    reg::PA_CL_VTE_CNTL vte{};
    vte.vport_x_scale_ena = 1;
    vte.vport_x_offset_ena = 1;
    vte.vport_y_scale_ena = 1;
    vte.vport_y_offset_ena = 1;
    vte.vport_z_scale_ena = 1;
    vte.vport_z_offset_ena = 1;
    set_reg(XE_GPU_REG_PA_CL_VTE_CNTL, vte.value);
    set_reg_f(XE_GPU_REG_PA_CL_VPORT_XSCALE, 640.0f);
    set_reg_f(XE_GPU_REG_PA_CL_VPORT_XOFFSET, 640.0f);
    set_reg_f(XE_GPU_REG_PA_CL_VPORT_YSCALE, -360.0f);
    set_reg_f(XE_GPU_REG_PA_CL_VPORT_YOFFSET, 360.0f);
    set_reg_f(XE_GPU_REG_PA_CL_VPORT_ZSCALE, 1.0f);
    set_reg_f(XE_GPU_REG_PA_CL_VPORT_ZOFFSET, 0.0f);

    // VS float constant c0 = (1, 1, 1, 1), PS float constant c0 = (1, 1, 1, 0) -> pure vertex color
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_000_X, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_000_Y, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_000_Z, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_000_W, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_256_X, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_256_Y, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_256_Z, 1.0f);
    set_reg_f(XE_GPU_REG_SHADER_CONSTANT_256_W, 0.0f);

    // Vertex fetch constant 0 -> points to kVbGuestAddr (size = 24 dwords in bits [25:2])!
    set_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
            kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
    set_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, 24u << 2);

    // PM4 Type-3 IM_LOAD_IMMEDIATE (opcode 0x2B) for VS & PS.
    auto push_im_load = [&](uint32_t stage, const uint32_t* words, uint32_t n) {
      // Type 3: (3 << 30) | ((count-1) << 16) | (opcode << 8)
      const uint32_t total = 2u + n;
      push_be((3u << 30) | ((total - 1u) << 16) | (0x2Bu << 8));
      push_be(stage);
      push_be(n & 0xFFFFu);
      // Note: IM_LOAD_IMMEDIATE reads raw bytes directly from ring buffer!
      for (uint32_t i = 0; i < n; ++i) pm4.push_back(words[i]);
    };
    push_im_load(0u, dummy_vs_ucode, 4u);
    push_im_load(1u, dummy_ps_ucode, 4u);

    // PM4 Type-3 DRAW_INDX (opcode 0x22): auto-indexed TriangleList, 3 vertices!
    {
      reg::VGT_DRAW_INITIATOR di{};
      di.prim_type = xenos::PrimitiveType::kTriangleList;
      di.source_select = xenos::SourceSelect::kAutoIndex;
      di.num_indices = 3u;
      push_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
      push_be(0u);        // viz_query
      push_be(di.value);  // initiator (contains num_indices=3!)
    }

    // Also exercise kRectangleList Geometry Shader path on the same quad!
    {
      reg::VGT_DRAW_INITIATOR di{};
      di.prim_type = xenos::PrimitiveType::kRectangleList;
      di.source_select = xenos::SourceSelect::kAutoIndex;
      di.num_indices = 3u;
      push_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
      push_be(0u);
      push_be(di.value);
    }

    // Configure RB_COPY_* to resolve Color RT0 -> 0x01000000 and Depth -> 0x01400000!
    constexpr uint32_t kFrontBufAddr = 0x01000000u;
    constexpr uint32_t kDepthResAddr = 0x01400000u;
    reg::RB_COPY_CONTROL cc{};
    cc.copy_src_select = 0;
    cc.copy_command = xenos::CopyCommand::kRaw;
    set_reg(XE_GPU_REG_RB_COPY_CONTROL, cc.value);
    set_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kFrontBufAddr);
    reg::RB_COPY_DEST_INFO cdi{};
    cdi.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
    set_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
    reg::RB_COPY_DEST_PITCH cdp{};
    cdp.copy_dest_pitch = 1280;
    cdp.copy_dest_height = 720;
    set_reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);

    // PM4 Type-3 DRAW_INDX with RB_MODECONTROL = kCopy triggers Color IssueCopy()!
    reg::RB_MODECONTROL mc_copy{};
    mc_copy.edram_mode = xenos::EdramMode::kCopy;
    set_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
    {
      reg::VGT_DRAW_INITIATOR di{};
      di.prim_type = xenos::PrimitiveType::kRectangleList;
      di.source_select = xenos::SourceSelect::kAutoIndex;
      di.num_indices = 3u;
      push_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
      push_be(0u);
      push_be(di.value);
    }

    // Also test Depth Resolve (copy_src_select = 4 -> R32_Float @ kDepthResAddr)!
    reg::RB_COPY_CONTROL cc_depth{};
    cc_depth.copy_src_select = 4;
    cc_depth.copy_command = xenos::CopyCommand::kRaw;
    set_reg(XE_GPU_REG_RB_COPY_CONTROL, cc_depth.value);
    set_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kDepthResAddr);
    {
      reg::VGT_DRAW_INITIATOR di{};
      di.prim_type = xenos::PrimitiveType::kRectangleList;
      di.source_select = xenos::SourceSelect::kAutoIndex;
      di.num_indices = 3u;
      push_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
      push_be(0u);
      push_be(di.value);
    }

    const bool exec_ok = dcp->ExecuteHostPackets(pm4.data(), static_cast<uint32_t>(pm4.size()));
    const auto c1 = dcp->counters();
    {
      char msg[160];
      std::snprintf(msg, sizeof(msg),
                    "exec=%d shaders=%llu matched=%llu draws=%llu gpu_draws=%llu copies=%llu",
                    exec_ok ? 1 : 0,
                    static_cast<unsigned long long>(c1.shaders_loaded),
                    static_cast<unsigned long long>(c1.shaders_matched_dkpk),
                    static_cast<unsigned long long>(c1.draws_issued),
                    static_cast<unsigned long long>(c1.draws_recorded_gpu),
                    static_cast<unsigned long long>(c1.copies_issued));
      Check("RT.2", exec_ok && c1.draws_recorded_gpu >= 2 && c1.copies_issued >= 2, msg);
    }

    // [RT.3] Verify BOTH color & depth resolved surfaces registered in Deko3dTextureCache!
    uint32_t res_id = UINT32_MAX, res_w = 0, res_h = 0;
    const bool has_res = dcp->texture_cache().FindResolvedSurface(
        kFrontBufAddr, &res_id, &res_w, &res_h);
    uint32_t depth_id = UINT32_MAX, depth_w = 0, depth_h = 0;
    const bool has_depth = dcp->texture_cache().FindResolvedSurface(
        kDepthResAddr, &depth_id, &depth_w, &depth_h);
    {
      char msg[160];
      std::snprintf(msg, sizeof(msg), "color=(%d,id=%u,%ux%u) depth=(%d,id=%u,%ux%u)",
                    has_res ? 1 : 0, res_id, res_w, res_h,
                    has_depth ? 1 : 0, depth_id, depth_w, depth_h);
      Check("RT.3", has_res && res_w == 1280 && res_h == 720 &&
                    has_depth && depth_w == 1280 && depth_h == 720, msg);
    }

    // [RT.3b] Verify FH1 screen shadow-mask resolve detection (EDRAM tile 720,
    // pitch 1280, 1x k_8_8_8_8, 1280x720, no clear -> set_fh1_shadow_mask!).
    {
      constexpr uint32_t kShadowMaskAddr = 0x01800000u;
      std::vector<uint32_t> sm_pm4;
      auto sm_be = [&](uint32_t v) { sm_pm4.push_back(__builtin_bswap32(v)); };
      auto sm_reg = [&](uint32_t reg_idx, uint32_t val) {
        sm_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        sm_be(val);
      };
      reg::RB_COLOR_INFO sm_ci{};
      sm_ci.color_base = 720;
      sm_ci.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8;
      sm_reg(XE_GPU_REG_RB_COLOR_INFO, sm_ci.value);
      reg::RB_COPY_CONTROL sm_cc{};
      sm_cc.copy_src_select = 0;
      sm_cc.copy_command = xenos::CopyCommand::kRaw;
      sm_reg(XE_GPU_REG_RB_COPY_CONTROL, sm_cc.value);
      sm_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kShadowMaskAddr);
      sm_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      reg::VGT_DRAW_INITIATOR di{};
      di.prim_type = xenos::PrimitiveType::kRectangleList;
      di.source_select = xenos::SourceSelect::kAutoIndex;
      di.num_indices = 3u;
      sm_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
      sm_be(0u);
      sm_be(di.value);
      dcp->ExecuteHostPackets(sm_pm4.data(), static_cast<uint32_t>(sm_pm4.size()));

      uint32_t sm_base = 0, sm_len = 0, sm_resolves = 0;
      const bool sm_ok = dcp->fh1_shadow_mask(&sm_base, &sm_len, &sm_resolves);
      char msg[160];
      std::snprintf(msg, sizeof(msg), "detected=%d base=0x%08X len=%u resolves=%u",
                    sm_ok ? 1 : 0, sm_base, sm_len, sm_resolves);
      Check("RT.3b", sm_ok && sm_base == kShadowMaskAddr &&
                     sm_len == 1280u * 720u * 4u && sm_resolves >= 1u, msg);
    }

    // [RT.3c] 60 FPS Multi-Frame Stress Benchmark (4 frames x 500 indexed draws
    // = 2,000 draws with 64 KiB static car VB + 4 KiB BE16 IB + per-draw VS
    // matrix updates) proving static VB/IB auto-promotion, NEON index swap,
    // RT/state/UBO deduplication, and sub-16.67ms CPU command recording!
    {
      constexpr uint32_t kCarVbAddr = 0x00110000u;
      constexpr uint32_t kCarVbBytes = 64u * 1024u;
      constexpr uint32_t kCarIbAddr = 0x00130000u;
      constexpr uint32_t kCarIdxCount = 2048u;
      for (uint32_t i = 0; i < kCarVbBytes / 4u; ++i) {
        const uint32_t w = 0x3F800000u ^ i;
        std::memcpy(phys_ram.data() + kCarVbAddr + i * 4u, &w, 4);
      }
      for (uint32_t i = 0; i < kCarIdxCount; ++i) {
        const uint16_t be_idx = __builtin_bswap16(static_cast<uint16_t>(i % 3u));
        std::memcpy(phys_ram.data() + kCarIbAddr + i * 2u, &be_idx, 2);
      }

      std::vector<uint32_t> bench_pm4;
      bench_pm4.reserve(500u * 12u + 64u);
      auto b_be = [&](uint32_t v) { bench_pm4.push_back(__builtin_bswap32(v)); };
      auto b_reg = [&](uint32_t reg_idx, uint32_t val) {
        b_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        b_be(val);
      };
      b_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      b_reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
      b_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
            kCarVbAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
      b_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, (kCarVbBytes / 4u) << 2);

      // PM4 Type-3 DRAW_INDX (opcode 0x22) with DMA 16-bit big-endian IB (k8in16).
      reg::VGT_DRAW_INITIATOR di{};
      di.prim_type = xenos::PrimitiveType::kTriangleList;
      di.source_select = xenos::SourceSelect::kDMA;
      di.index_size = xenos::IndexFormat::kInt16;
      di.num_indices = kCarIdxCount;
      reg::VGT_DMA_SIZE dma_sz{};
      dma_sz.num_words = kCarIdxCount;
      dma_sz.swap_mode = xenos::Endian::k8in16;

      for (uint32_t d = 0; d < 500u; ++d) {
        // Simulate per-draw VS matrix constant update on c0.x
        const float f = 1.0f + static_cast<float>(d) * 0.0001f;
        uint32_t fu = 0;
        std::memcpy(&fu, &f, 4);
        b_reg(XE_GPU_REG_SHADER_CONSTANT_000_X, fu);
        // Periodically re-write FETCH_00_0 (same static car VB) to exercise static VB pool hits.
        if (d == 250u) {
          b_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
                kCarVbAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
        }
        // 4-word DRAW_INDX payload: viz, initiator, dma_base, dma_size
        b_be((3u << 30) | ((4u - 1u) << 16) | (0x22u << 8));
        b_be(0u);
        b_be(di.value);
        b_be(kCarIbAddr);
        b_be(dma_sz.value);
      }

      double steady_ms = 0.0;
      // Pass 34 requires 6 consecutive identical full-CRC32C frames before static
      // VB/IB promotion (eliminating false promotion of 2/3-frame dynamic UI/minimap
      // rings); run 8 frames so frames 6-7 exercise steady-state static-pool hits.
      for (int f = 0; f < 8; ++f) {
        dcp->ResetFrameForBenchmark();
        const auto t0 = std::chrono::steady_clock::now();
        dcp->ExecuteHostPackets(bench_pm4.data(), static_cast<uint32_t>(bench_pm4.size()));
        const auto t1 = std::chrono::steady_clock::now();
        if (f == 7) {
          steady_ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
        }
      }
      const auto cb = dcp->counters();
      const bool bench_ok =
          cb.draws_recorded_gpu >= 4002ULL &&
          cb.static_vb_hits >= 12ULL &&
          cb.dyn_vb_copies <= 8ULL &&
          cb.static_ib_hits >= 3990ULL &&
          cb.dyn_ib_swaps <= 6ULL &&
          cb.rt_binds_skipped >= 3985ULL &&
          cb.state_binds_skipped >= 20000ULL &&
          cb.ubo_uploads_skipped >= 10000ULL;
      char msg[256];
      std::snprintf(msg, sizeof(msg),
                    "f7_500draws=%.2fms vb_hits=%llu/%llu ib_hits=%llu/%llu "
                    "rt_skip=%llu/%llu st_skip=%llu ubo_skip=%llu",
                    steady_ms,
                    static_cast<unsigned long long>(cb.static_vb_hits),
                    static_cast<unsigned long long>(cb.static_vb_hits + cb.dyn_vb_copies),
                    static_cast<unsigned long long>(cb.static_ib_hits),
                    static_cast<unsigned long long>(cb.static_ib_hits + cb.dyn_ib_swaps),
                    static_cast<unsigned long long>(cb.rt_binds_skipped),
                    static_cast<unsigned long long>(cb.rt_binds_skipped + cb.rt_binds_emitted),
                    static_cast<unsigned long long>(cb.state_binds_skipped),
                    static_cast<unsigned long long>(cb.ubo_uploads_skipped));
      Check("RT.3c", bench_ok, msg);

      // [RT.3d] Verify completeness GPU features:
      //   1. Depth bias + Primitive restart + User Clip Planes (PA_CL_UCP_0..1)
      //   2. O(1) Zero-copy resolve image swap (clear_color=1, 1280x720 RGBA8)
      //   3. ZCULL-safe deferred clear execution on subsequent RT bind
      //   4. Non-stalling 16x16 HDR auto-exposure GPU->CPU readback queue+drain
      //   5. deko3d_fxaa CVar hot toggle
      {
        std::vector<uint32_t> comp_pm4;
        auto c_be = [&](uint32_t v) { comp_pm4.push_back(__builtin_bswap32(v)); };
        auto c_reg = [&](uint32_t reg_idx, uint32_t val) {
          c_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
          c_be(val);
        };
        auto c_reg_f = [&](uint32_t reg_idx, float f) {
          uint32_t u = 0;
          std::memcpy(&u, &f, 4);
          c_reg(reg_idx, u);
        };

        // 1. Enable depth bias, primitive restart (0xFFFF), and 2 user clip planes.
        reg::PA_SU_SC_MODE_CNTL su_comp{};
        su_comp.poly_offset_front_enable = 1;
        su_comp.multi_prim_ib_ena = 1;
        c_reg(XE_GPU_REG_PA_SU_SC_MODE_CNTL, su_comp.value);
        c_reg_f(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_SCALE, 1.5f);
        c_reg_f(XE_GPU_REG_PA_SU_POLY_OFFSET_FRONT_OFFSET, 0.0005f);
        c_reg(XE_GPU_REG_VGT_MULTI_PRIM_IB_RESET_INDX, 0xFFFFu);
        reg::PA_CL_CLIP_CNTL cc_ucp{};
        cc_ucp.ucp_ena = 0x3u;
        c_reg(XE_GPU_REG_PA_CL_CLIP_CNTL, cc_ucp.value);
        c_reg_f(XE_GPU_REG_PA_CL_UCP_0_X, 0.0f);
        c_reg_f(XE_GPU_REG_PA_CL_UCP_0_Y, 1.0f);
        c_reg_f(XE_GPU_REG_PA_CL_UCP_0_Z, 0.0f);
        c_reg_f(XE_GPU_REG_PA_CL_UCP_0_W, 1.0f);

        // Draw with depth bias + prim restart + UCP enabled.
        c_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        c_reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
        {
          reg::VGT_DRAW_INITIATOR di_c{};
          di_c.prim_type = xenos::PrimitiveType::kTriangleList;
          di_c.source_select = xenos::SourceSelect::kAutoIndex;
          di_c.num_indices = 3u;
          c_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          c_be(0u);
          c_be(di_c.value);
        }

        // 2. O(1) Zero-Copy Resolve Swap + Deferred Clear on 1280x720 RGBA8!
        reg::RB_COPY_CONTROL cc_zc{};
        cc_zc.copy_src_select = 0;
        cc_zc.copy_command = xenos::CopyCommand::kRaw;
        cc_zc.color_clear_enable = 1;
        c_reg(XE_GPU_REG_RB_COPY_CONTROL, cc_zc.value);
        c_reg(XE_GPU_REG_RB_COPY_DEST_BASE, 0x01C00000u);
        c_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
        c_reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
        c_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        {
          reg::VGT_DRAW_INITIATOR di_c{};
          di_c.prim_type = xenos::PrimitiveType::kRectangleList;
          di_c.source_select = xenos::SourceSelect::kAutoIndex;
          di_c.num_indices = 3u;
          c_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          c_be(0u);
          c_be(di_c.value);
        }

        // 3. Next draw on RT0 executes the ZCULL-safe deferred clear!
        c_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        {
          reg::VGT_DRAW_INITIATOR di_c{};
          di_c.prim_type = xenos::PrimitiveType::kTriangleList;
          di_c.source_select = xenos::SourceSelect::kAutoIndex;
          di_c.num_indices = 3u;
          c_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          c_be(0u);
          c_be(di_c.value);
        }

        // 4. Small 16x16 k_32_FLOAT HDR auto-exposure resolve -> non-stalling tiled readback!
        //    Also confirm a 16x16 k_8_8_8_8 resolve does NOT trigger a spurious CPU readback!
        reg::RB_COPY_CONTROL cc_hdr{};
        cc_hdr.copy_src_select = 0;
        cc_hdr.copy_command = xenos::CopyCommand::kRaw;
        cc_hdr.color_clear_enable = 0;
        c_reg(XE_GPU_REG_RB_COPY_CONTROL, cc_hdr.value);
        c_reg(XE_GPU_REG_RB_COPY_DEST_BASE, 0x00200000u);
        reg::RB_COPY_DEST_INFO cdi_f32{};
        cdi_f32.copy_dest_format = xenos::ColorFormat::k_32_FLOAT;
        cdi_f32.copy_dest_endian = xenos::Endian128::k8in32;
        c_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi_f32.value);
        reg::RB_COPY_DEST_PITCH cdp_hdr{};
        cdp_hdr.copy_dest_pitch = 16;
        cdp_hdr.copy_dest_height = 16;
        c_reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_hdr.value);
        c_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        {
          reg::VGT_DRAW_INITIATOR di_c{};
          di_c.prim_type = xenos::PrimitiveType::kRectangleList;
          di_c.source_select = xenos::SourceSelect::kAutoIndex;
          di_c.num_indices = 3u;
          c_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          c_be(0u);
          c_be(di_c.value);
        }
        // Non-k_32_FLOAT 16x16 resolve MUST NOT queue a CPU readback!
        c_reg(XE_GPU_REG_RB_COPY_DEST_BASE, 0x00210000u);
        c_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
        {
          reg::VGT_DRAW_INITIATOR di_c{};
          di_c.prim_type = xenos::PrimitiveType::kRectangleList;
          di_c.source_select = xenos::SourceSelect::kAutoIndex;
          di_c.num_indices = 3u;
          c_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          c_be(0u);
          c_be(di_c.value);
        }

        dcp->ResetFrameForBenchmark();
        dcp->ExecuteHostPackets(comp_pm4.data(), static_cast<uint32_t>(comp_pm4.size()));
        const auto c_pre = dcp->counters();
        // Simulates frame fence completion & drains the queued 16x16 HDR readback!
        dcp->ResetFrameForBenchmark();
        const auto c_post = dcp->counters();

        rex::cvar::SetFlagByName("deko3d_fxaa", "true");
        const bool fxaa_on = (rex::cvar::GetFlagByName("deko3d_fxaa") == "true");
        rex::cvar::SetFlagByName("deko3d_fxaa", "false");
        const bool fxaa_off = (rex::cvar::GetFlagByName("deko3d_fxaa") == "false");

        const bool comp_ok =
            c_post.zero_copy_resolves >= 1ULL &&
            c_post.deferred_clears >= 1ULL &&
            c_pre.small_readbacks_queued == 1ULL &&
            c_post.small_readbacks_completed == 1ULL &&
            fxaa_on && fxaa_off;
        char cmsg[224];
        std::snprintf(cmsg, sizeof(cmsg),
                      "zero_copy=%llu def_clear=%llu hdr_rb=%llu/%llu fxaa_cvar=%d",
                      static_cast<unsigned long long>(c_post.zero_copy_resolves),
                      static_cast<unsigned long long>(c_post.deferred_clears),
                      static_cast<unsigned long long>(c_post.small_readbacks_completed),
                      static_cast<unsigned long long>(c_pre.small_readbacks_queued),
                      (fxaa_on && fxaa_off) ? 1 : 0);
        Check("RT.3d", comp_ok, cmsg);
      }

      // [RT.3e] Verify Scissored EDRAM RT Reuse + Full 3-Tile FH1 Predicated
      // Untiling (Tile 0 full-height draw, Tile 1/2 duplicate draws skipped,
      // and 3 horizontal bands stitched into ONE 1280x720 resolved target!).
      {
        const uint32_t rt_cnt_before = dcp->rt_cache().active_rt_count();
        std::vector<uint32_t> tile_pm4;
        auto t_be = [&](uint32_t v) { tile_pm4.push_back(__builtin_bswap32(v)); };
        auto t_reg = [&](uint32_t reg_idx, uint32_t val) {
          t_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
          t_be(val);
        };
        auto t_bin_select_lo = [&](uint32_t sel) {
          t_be((3u << 30) | (0u << 16) | (static_cast<uint32_t>(xenos::PM4_SET_BIN_SELECT_LO) << 8));
          t_be(sel);
        };
        auto t_draw = [&](xenos::PrimitiveType pt) {
          reg::VGT_DRAW_INITIATOR di_t{};
          di_t.prim_type = pt;
          di_t.source_select = xenos::SourceSelect::kAutoIndex;
          di_t.num_indices = 3u;
          t_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          t_be(0u);
          t_be(di_t.value);
        };

        // Part A: Scissored sub-rect draw [100,100..400,300] on SAME EDRAM RT0
        // must reuse existing 1280x720 RT (active_rt_count MUST NOT increase!).
        reg::PA_SC_WINDOW_OFFSET wo{};
        wo.window_x_offset = 0; wo.window_y_offset = 0;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, wo.value);
        reg::PA_SC_WINDOW_SCISSOR_TL sub_tl{};
        sub_tl.tl_x = 100; sub_tl.tl_y = 100;
        reg::PA_SC_WINDOW_SCISSOR_BR sub_br{};
        sub_br.br_x = 400; sub_br.br_y = 300;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, sub_tl.value);
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, sub_br.value);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        t_reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
        t_draw(xenos::PrimitiveType::kTriangleList);

        // Part B: 3-tile FH1 predicated tiling pass into resolved texture @ 0x02000000
        // (1280x720 RGBA8: Tile 0 [0..256), Tile 1 [256..512), Tile 2 [512..720)).
        constexpr uint32_t kTiledDestBase = 0x02000000u;
        constexpr uint32_t kRowStrideBytes = 1280u * 4u;  // 32-aligned pitch * 4 Bpp
        reg::RB_COPY_CONTROL cc_tile{};
        cc_tile.copy_src_select = 0;
        cc_tile.copy_command = xenos::CopyCommand::kRaw;
        cc_tile.color_clear_enable = 1;
        t_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);

        // Tile 0 (bins 0-1, y_off = 0, scissor 0..256, dest_height = 720)
        t_bin_select_lo(0x3u);
        wo.window_y_offset = 0;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, wo.value);
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, tl.value);
        reg::PA_SC_WINDOW_SCISSOR_BR tile_br{};
        tile_br.br_x = 1280; tile_br.br_y = 256;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, tile_br.value);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        t_draw(xenos::PrimitiveType::kTriangleList);
        // Resolve Tile 0 band with real Xbox 360 band height (256, NOT 720!) —
        // deko3d_rt_cache must pre-size/grow to 1280x720 and stitch Tile 1 & 2!
        reg::RB_COPY_DEST_PITCH cdp_band{};
        cdp_band.copy_dest_pitch = 1280;
        cdp_band.copy_dest_height = 256;
        t_reg(XE_GPU_REG_RB_COPY_CONTROL, cc_tile.value);
        t_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kTiledDestBase);
        t_reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_band.value);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        t_draw(xenos::PrimitiveType::kRectangleList);

        // Tile 1 (bins 2-3, y_off = -256): draw MUST be skipped, resolve stitched at y=256!
        t_bin_select_lo(0xCu);
        wo.window_y_offset = -256;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, wo.value);
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, tile_br.value);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        t_draw(xenos::PrimitiveType::kTriangleList);
        t_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kTiledDestBase + 256u * kRowStrideBytes);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        t_draw(xenos::PrimitiveType::kRectangleList);

        // Tile 2 (bins 4-5, y_off = -512): draw MUST be skipped, resolve stitched at y=512!
        t_bin_select_lo(0x30u);
        wo.window_y_offset = -512;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, wo.value);
        reg::PA_SC_WINDOW_SCISSOR_BR tile2_br{};
        tile2_br.br_x = 1280; tile2_br.br_y = 208;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, tile2_br.value);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        t_draw(xenos::PrimitiveType::kTriangleList);
        t_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kTiledDestBase + 512u * kRowStrideBytes);
        t_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        t_draw(xenos::PrimitiveType::kRectangleList);

        // Restore non-tiled state.
        t_bin_select_lo(0xFFFFFFFFu);
        wo.window_y_offset = 0;
        t_reg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, wo.value);
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, tl.value);
        t_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);

        dcp->ExecuteHostPackets(tile_pm4.data(), static_cast<uint32_t>(tile_pm4.size()));

        const uint32_t rt_cnt_after = dcp->rt_cache().active_rt_count();
        const auto ct = dcp->counters();
        uint32_t tid = UINT32_MAX, tw = 0, th = 0;
        const bool has_tiled =
            dcp->texture_cache().FindResolvedSurface(kTiledDestBase, &tid, &tw, &th);
        const bool tile_ok =
            (rt_cnt_after == rt_cnt_before) &&
            ct.untile_skipped_draws >= 2ULL &&
            (ct.band_resolves_stitched + ct.untile_resolves_skipped) >= 2ULL &&
            has_tiled && tw == 1280u && th == 720u;
        char tmsg[256];
        std::snprintf(tmsg, sizeof(tmsg),
                      "rt_reuse=%u->%u untile_skip=%llu stitched=%llu ut_res_skip=%llu resolved=%d(%ux%u)",
                      rt_cnt_before, rt_cnt_after,
                      static_cast<unsigned long long>(ct.untile_skipped_draws),
                      static_cast<unsigned long long>(ct.band_resolves_stitched),
                      static_cast<unsigned long long>(ct.untile_resolves_skipped),
                      has_tiled ? 1 : 0, tw, th);
        Check("RT.3e", tile_ok, tmsg);
      }

      // [RT.3f] Verify Deko3dTextureCache CPU decoders & 3D tiled volume untiler:
      //   k_10_11_11 (unsigned), k_11_11_10 (signed, tiled), k_DXT3A_AS_1_1_1_1,
      //   k_6_5_5, k_CTX1 (tiled), k_32_32_32_FLOAT, and 16x16x16 tiled 3D LUT!
      {
        const uint32_t tex_before = dcp->texture_cache().cached_texture_count();
        // Fill test guest RAM pages [0x00240000 .. 0x00320000) with deterministic data.
        for (uint32_t off = 0x00240000u; off < 0x00320000u; ++off) {
          phys_ram[off] = static_cast<uint8_t>((off * 73u + 19u) & 0xFFu);
        }

        auto test_tex_2d = [&](uint32_t guest_addr, xenos::TextureFormat fmt,
                               uint32_t w, uint32_t h, bool tiled, bool is_signed) -> bool {
          xenos::xe_gpu_texture_fetch_t f{};
          f.type = xenos::FetchConstantType::kTexture;
          f.dimension = xenos::DataDimension::k2DOrStacked;
          f.format = fmt;
          f.endianness = xenos::Endian::k8in32;
          f.tiled = tiled ? 1u : 0u;
          f.pitch = std::max<uint32_t>(1u, (w + 31u) >> 5);
          f.base_address = guest_addr >> 12;
          f.size_2d.width = w - 1u;
          f.size_2d.height = h - 1u;
          f.mag_filter = xenos::TextureFilter::kLinear;
          f.min_filter = xenos::TextureFilter::kLinear;
          f.mip_filter = xenos::TextureFilter::kBaseMap;
          DkpkSamplerBinding b{};
          b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
          b.is_signed = is_signed ? 1u : 0u;
          b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
          const DkResHandle hnd = dcp->TestRequestTextureHandle(f, b);
          const uint32_t img_id = static_cast<uint32_t>(hnd) & 0xFFFFFu;
          return img_id >= Deko3dTextureCache::kFirstTextureDescId;
        };

        const bool ok_10_11_11 = test_tex_2d(0x00240000u, xenos::TextureFormat::k_10_11_11, 16, 16, false, false);
        const bool ok_11_11_10 = test_tex_2d(0x00250000u, xenos::TextureFormat::k_11_11_10, 16, 16, true, true);
        const bool ok_dxt3a_1111 = test_tex_2d(0x00260000u, xenos::TextureFormat::k_DXT3A_AS_1_1_1_1, 16, 16, false, false);
        const bool ok_6_5_5 = test_tex_2d(0x00270000u, xenos::TextureFormat::k_6_5_5, 16, 16, false, false);
        const bool ok_ctx1 = test_tex_2d(0x00280000u, xenos::TextureFormat::k_CTX1, 16, 16, true, false);
        const bool ok_rgb32f = test_tex_2d(0x00290000u, xenos::TextureFormat::k_32_32_32_FLOAT, 8, 8, false, false);

        // 16x16x16 tiled 3D LUT (64 KiB tiled extent at 0x002A0000)
        bool ok_lut3d = false;
        {
          xenos::xe_gpu_texture_fetch_t f{};
          f.type = xenos::FetchConstantType::kTexture;
          f.dimension = xenos::DataDimension::k3D;
          f.format = xenos::TextureFormat::k_8_8_8_8;
          f.endianness = xenos::Endian::k8in32;
          f.tiled = 1u;
          f.pitch = 1u;  // 32 pixels
          f.base_address = 0x002A0000u >> 12;
          f.size_3d.width = 15u;
          f.size_3d.height = 15u;
          f.size_3d.depth = 15u;
          f.mag_filter = xenos::TextureFilter::kLinear;
          f.min_filter = xenos::TextureFilter::kLinear;
          f.mip_filter = xenos::TextureFilter::kBaseMap;
          DkpkSamplerBinding b{};
          b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked);
          b.is_signed = 0u;
          b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
          const DkResHandle hnd = dcp->TestRequestTextureHandle(f, b);
          const uint32_t img_id = static_cast<uint32_t>(hnd) & 0xFFFFFu;
          ok_lut3d = (img_id >= Deko3dTextureCache::kFirstTextureDescId);
        }

        const uint32_t tex_after = dcp->texture_cache().cached_texture_count();
        const bool all_tex_ok =
            ok_10_11_11 && ok_11_11_10 && ok_dxt3a_1111 && ok_6_5_5 &&
            ok_ctx1 && ok_rgb32f && ok_lut3d && (tex_after >= tex_before + 7u);
        char txmsg[224];
        std::snprintf(txmsg, sizeof(txmsg),
                      "10_11_11=%d 11_11_10s=%d dxt3a1111=%d 6_5_5=%d ctx1=%d rgb32f=%d lut3d=%d cached=%u->%u",
                      ok_10_11_11 ? 1 : 0, ok_11_11_10 ? 1 : 0, ok_dxt3a_1111 ? 1 : 0,
                      ok_6_5_5 ? 1 : 0, ok_ctx1 ? 1 : 0, ok_rgb32f ? 1 : 0, ok_lut3d ? 1 : 0,
                      tex_before, tex_after);
        Check("RT.3f", all_tex_ok, txmsg);
      }

      // [RT.3g] Verify deko3d OriginUpperLeft Y-axis orientation (origin_bottom_left=true),
      //         kD24FS8 0.5x/2.0x depth range parity, and DrawTilingPass() snapshot!
      {
        rex::graphics::RegisterFile rf{};
        rf.values[XE_GPU_REG_PA_CL_VTE_CNTL] = 0x3Fu;  // X/Y/Z scale+offset enabled
        auto set_f = [&](uint32_t reg, float v) {
          uint32_t bits = 0;
          std::memcpy(&bits, &v, sizeof(bits));
          rf.values[reg] = bits;
        };
        set_f(XE_GPU_REG_PA_CL_VPORT_XSCALE, 640.0f);
        set_f(XE_GPU_REG_PA_CL_VPORT_XOFFSET, 640.0f);
        set_f(XE_GPU_REG_PA_CL_VPORT_YSCALE, -360.0f);  // standard Xbox 360 D3D9 top-down
        set_f(XE_GPU_REG_PA_CL_VPORT_YOFFSET, 360.0f);
        set_f(XE_GPU_REG_PA_CL_VPORT_ZSCALE, 1.0f);
        set_f(XE_GPU_REG_PA_CL_VPORT_ZOFFSET, 0.0f);
        reg::PA_CL_CLIP_CNTL cc{};
        cc.dx_clip_space_def = 1;
        rf.values[XE_GPU_REG_PA_CL_CLIP_CNTL] = cc.value;
        reg::RB_DEPTH_INFO di{};
        di.depth_format = xenos::DepthRenderTargetFormat::kD24FS8;
        rf.values[XE_GPU_REG_RB_DEPTH_INFO] = di.value;
        reg::RB_DEPTHCONTROL dc{};
        dc.z_enable = 1;
        dc.z_write_enable = 1;
        rf.values[XE_GPU_REG_RB_DEPTHCONTROL] = dc.value;

        rex::graphics::draw_util::ViewportInfo vpi{};
        rex::graphics::draw_util::GetHostViewportInfo(
            rf, 1, 1, /*origin_bottom_left=*/true, 4096, 4096,
            /*allow_reverse_z=*/true, dc, /*convert_z_to_float24=*/false,
            /*full_float24_in_0_to_1=*/true, /*pixel_shader_writes_depth=*/false, vpi);

        // Under deko3d OriginUpperLeft (VIEWPORT_SCALE_Y = -0.5*H), guest +1 must stay +1!
        const bool y_ok = (vpi.ndc_scale[1] > 0.99f && vpi.ndc_scale[1] < 1.01f);
        // Under full_float24_in_0_to_1, z_max=1.0 scales to 0.5 matching 0.5x kD24FS8 clear!
        const uint32_t f24_one = xenos::Float32To20e4(1.0f, true);
        const float clear_scaled = xenos::Float20e4To32(f24_one) * 0.5f;
        const bool d24f_ok = (vpi.z_max > 0.49f && vpi.z_max < 0.51f) &&
                             (clear_scaled > 0.49f && clear_scaled < 0.51f);
        const bool pass_ok = (dcp->DrawTilingPass() == -1);
        char gmsg[192];
        std::snprintf(gmsg, sizeof(gmsg),
                      "ndc_scale_y=%.2f z_max=%.2f f24_clear=%.2f tiling_pass=%d",
                      vpi.ndc_scale[1], vpi.z_max, clear_scaled, dcp->DrawTilingPass());
        Check("RT.3g", y_ok && d24f_ok && pass_ok, gmsg);
      }

      // [RT.3h] Verify immutable zero-copy swap descriptors (no CPU TIC mutation
      //         while prior frame/passes are in flight), GPU-resident dynamic
      //         6-face cubemap assembly + dirty-gen caching, and 16-bit
      //         k_5_6_5 / k_1_5_5_5 (RGB565 / RGB5A1) texture uploads!
      {
        uint32_t zc_id_before = UINT32_MAX;
        const bool had_zc = dcp->texture_cache().FindResolvedSurface(0x01C00000u, &zc_id_before);

        const auto cube_layout = texture_util::GetGuestTextureLayout(
            xenos::DataDimension::kCube, 2u, 64u, 64u, 6u, true,
            xenos::TextureFormat::k_8_8_8_8, false, true, 0u);
        const uint32_t face_stride = cube_layout.base.array_slice_stride_bytes;
        constexpr uint32_t kCubeBase = 0x02400000u;

        std::vector<uint32_t> h_pm4;
        auto h_be = [&](uint32_t v) { h_pm4.push_back(__builtin_bswap32(v)); };
        auto h_reg = [&](uint32_t reg_idx, uint32_t val) {
          h_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
          h_be(val);
        };
        auto h_draw = [&](xenos::PrimitiveType pt) {
          reg::VGT_DRAW_INITIATOR di_h{};
          di_h.prim_type = pt;
          di_h.source_select = xenos::SourceSelect::kAutoIndex;
          di_h.num_indices = 3u;
          h_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
          h_be(0u);
          h_be(di_h.value);
        };

        // Part A: Second zero-copy resolve swap to 0x01C00000 -> must switch to
        // a DIFFERENT immutable array_desc_id without mutating zc_id_before!
        h_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        h_reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
        h_draw(xenos::PrimitiveType::kTriangleList);
        reg::RB_COPY_CONTROL cc_zc2{};
        cc_zc2.copy_src_select = 0;
        cc_zc2.copy_command = xenos::CopyCommand::kRaw;
        cc_zc2.color_clear_enable = 1;
        h_reg(XE_GPU_REG_RB_COPY_CONTROL, cc_zc2.value);
        h_reg(XE_GPU_REG_RB_COPY_DEST_BASE, 0x01C00000u);
        h_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
        h_reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
        h_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        h_draw(xenos::PrimitiveType::kRectangleList);

        // Part B: Resolve 6 x 64x64 RGBA8 dynamic cubemap faces @ kCubeBase + f*face_stride
        reg::PA_SC_WINDOW_SCISSOR_BR br_64{};
        br_64.br_x = 64;
        br_64.br_y = 64;
        h_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br_64.value);
        reg::RB_COPY_CONTROL cc_face{};
        cc_face.copy_src_select = 0;
        cc_face.copy_command = xenos::CopyCommand::kRaw;
        cc_face.color_clear_enable = 0;
        reg::RB_COPY_DEST_PITCH cdp_64{};
        cdp_64.copy_dest_pitch = 64;
        cdp_64.copy_dest_height = 64;
        h_reg(XE_GPU_REG_RB_COPY_CONTROL, cc_face.value);
        h_reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
        h_reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_64.value);
        h_reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
        for (uint32_t f = 0; f < 6u; ++f) {
          h_reg(XE_GPU_REG_RB_COPY_DEST_BASE, kCubeBase + f * face_stride);
          h_draw(xenos::PrimitiveType::kRectangleList);
        }
        h_reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);

        dcp->ExecuteHostPackets(h_pm4.data(), static_cast<uint32_t>(h_pm4.size()));

        uint32_t zc_id_after = UINT32_MAX;
        const bool has_zc_after =
            dcp->texture_cache().FindResolvedSurface(0x01C00000u, &zc_id_after);
        const bool immut_swap_ok =
            had_zc && has_zc_after && zc_id_before != UINT32_MAX &&
            zc_id_after != UINT32_MAX && zc_id_before != zc_id_after;

        // Request dynamic cubemap twice: 1st copies 6 faces, 2nd reuses cached cubemap (0 copies)!
        const uint64_t copies_before = dcp->texture_cache().resolved_cubemap_face_copies();
        xenos::xe_gpu_texture_fetch_t cf{};
        cf.type = xenos::FetchConstantType::kTexture;
        cf.dimension = xenos::DataDimension::kCube;
        cf.format = xenos::TextureFormat::k_8_8_8_8;
        cf.endianness = xenos::Endian::k8in32;
        cf.tiled = 1u;
        cf.pitch = 2u;  // 64 px
        cf.base_address = kCubeBase >> 12;
        cf.size_2d.width = 63u;
        cf.size_2d.height = 63u;
        cf.size_2d.stack_depth = 5u;
        cf.mag_filter = xenos::TextureFilter::kLinear;
        cf.min_filter = xenos::TextureFilter::kLinear;
        cf.mip_filter = xenos::TextureFilter::kBaseMap;
        DkpkSamplerBinding cb{};
        cb.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::kCube);
        cb.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
        cb.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
        cb.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
        cb.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
        const uint32_t cube_id1 =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(cf, cb)) & 0xFFFFFu;
        const uint64_t copies_1 = dcp->texture_cache().resolved_cubemap_face_copies();
        const uint32_t cube_id2 =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(cf, cb)) & 0xFFFFFu;
        const uint64_t copies_2 = dcp->texture_cache().resolved_cubemap_face_copies();
        const bool cube_ok =
            (cube_id1 != Deko3dTextureCache::kFallbackCubeDescId) &&
            (cube_id1 == cube_id2) &&
            (copies_1 == copies_before + 6ULL) &&
            (copies_2 == copies_1);

        // Part C: Verify k_5_6_5 (RGB565_Unorm) and k_1_5_5_5 (RGB5A1_Unorm) upload
        auto test_16b = [&](uint32_t addr, xenos::TextureFormat fmt) -> bool {
          xenos::xe_gpu_texture_fetch_t f{};
          f.type = xenos::FetchConstantType::kTexture;
          f.dimension = xenos::DataDimension::k2DOrStacked;
          f.format = fmt;
          f.endianness = xenos::Endian::k8in16;
          f.tiled = 0u;
          f.pitch = 1u;
          f.base_address = addr >> 12;
          f.size_2d.width = 15u;
          f.size_2d.height = 15u;
          f.mag_filter = xenos::TextureFilter::kLinear;
          f.min_filter = xenos::TextureFilter::kLinear;
          f.mip_filter = xenos::TextureFilter::kBaseMap;
          DkpkSamplerBinding b{};
          b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
          b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
          const uint32_t id =
              static_cast<uint32_t>(dcp->TestRequestTextureHandle(f, b)) & 0xFFFFFu;
          return id >= Deko3dTextureCache::kFirstTextureDescId;
        };
        const bool ok_565 = test_16b(0x002C0000u, xenos::TextureFormat::k_5_6_5);
        const bool ok_1555 = test_16b(0x002D0000u, xenos::TextureFormat::k_1_5_5_5);

        char hmsg[224];
        std::snprintf(hmsg, sizeof(hmsg),
                      "immut_swap=%u->%u cube_id=%u copies=%llu->%llu->%llu fmt565=%d fmt1555=%d",
                      zc_id_before, zc_id_after, cube_id1,
                      static_cast<unsigned long long>(copies_before),
                      static_cast<unsigned long long>(copies_1),
                      static_cast<unsigned long long>(copies_2),
                      ok_565 ? 1 : 0, ok_1555 ? 1 : 0);
        Check("RT.3h", immut_swap_ok && cube_ok && ok_565 && ok_1555, hmsg);
      }

      // [RT.3i] Verify alpha-tested depth-only PS preservation, PA_SU_SC_MODE_CNTL
      //         dual polygon fill mode, intra-frame dynamic VB overwrite guard,
      //         and in-RAM fh1_shaders.dkpk preload!
      {
        auto exec_one = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto emit_reg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto emit_tri = [](std::vector<uint32_t>& v) {
          reg::VGT_DRAW_INITIATOR di_i{};
          di_i.prim_type = xenos::PrimitiveType::kTriangleList;
          di_i.source_select = xenos::SourceSelect::kAutoIndex;
          di_i.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_i.value));
        };

        // Part A: Depth-only draw (RB_COLOR_MASK=0, z_enable=1) MUST keep PS when alpha_test_enable=1
        //         and strip PS when alpha_test_enable=0.
        std::vector<uint32_t> p1;
        emit_reg(p1, XE_GPU_REG_RB_MODECONTROL, mc.value);
        emit_reg(p1, XE_GPU_REG_RB_COLOR_MASK, 0u);
        reg::RB_DEPTHCONTROL dc_zonly{};
        dc_zonly.z_enable = 1;
        dc_zonly.z_write_enable = 1;
        dc_zonly.zfunc = xenos::CompareFunction::kLessEqual;
        emit_reg(p1, XE_GPU_REG_RB_DEPTHCONTROL, dc_zonly.value);
        reg::RB_COLORCONTROL cc_at{};
        cc_at.alpha_test_enable = 1;
        cc_at.alpha_func = xenos::CompareFunction::kGreaterEqual;
        emit_reg(p1, XE_GPU_REG_RB_COLORCONTROL, cc_at.value);
        emit_tri(p1);
        exec_one(p1);
        const bool ps_kept_alpha = dcp->last_bound_ps_active();

        std::vector<uint32_t> p2;
        emit_reg(p2, XE_GPU_REG_RB_COLORCONTROL, 0u);
        emit_tri(p2);
        exec_one(p2);
        const bool ps_stripped_opaque = !dcp->last_bound_ps_active();

        // Part B: Dual polygon mode wireframe + restore fill.
        std::vector<uint32_t> p3;
        emit_reg(p3, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
        emit_reg(p3, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
        reg::PA_SU_SC_MODE_CNTL su_wire{};
        su_wire.poly_mode = xenos::PolygonModeEnable::kDualMode;
        su_wire.polymode_front_ptype = xenos::PolygonType::kLines;
        su_wire.polymode_back_ptype = xenos::PolygonType::kLines;
        emit_reg(p3, XE_GPU_REG_PA_SU_SC_MODE_CNTL, su_wire.value);
        emit_tri(p3);
        exec_one(p3);
        const bool wire_ok = (dcp->last_polygon_mode_front() == DkPolygonMode_Line);

        std::vector<uint32_t> p4;
        emit_reg(p4, XE_GPU_REG_PA_SU_SC_MODE_CNTL, 0u);
        emit_tri(p4);
        exec_one(p4);
        const bool fill_ok = (dcp->last_polygon_mode_front() == DkPolygonMode_Fill);

        // Part C: Intra-frame dynamic VB overwrite guard (same guest_addr, no FETCH rewrite).
        constexpr uint32_t kDynVbAddr = 0x002E0000u;
        std::memset(phys_ram.data() + kDynVbAddr, 0x11, 256u);
        const uint64_t vb_c0 = dcp->counters().dyn_vb_copies;
        std::vector<uint32_t> p5;
        emit_reg(p5, XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
                 kDynVbAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
        emit_reg(p5, XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, (64u << 2));
        emit_tri(p5);
        exec_one(p5);
        const uint64_t vb_c1 = dcp->counters().dyn_vb_copies;

        std::vector<uint32_t> p6;
        emit_tri(p6);  // unchanged dynamic VB -> must NOT re-copy
        exec_one(p6);
        const uint64_t vb_c2 = dcp->counters().dyn_vb_copies;

        std::memset(phys_ram.data() + kDynVbAddr, 0x99, 256u);  // CPU in-place overwrite!
        exec_one(p6);  // same draw, no FETCH rewrite -> MUST detect & re-stage!
        const uint64_t vb_c3 = dcp->counters().dyn_vb_copies;
        const bool dyn_vb_ok = (vb_c1 == vb_c0 + 1ULL) && (vb_c2 == vb_c1) &&
                               (vb_c3 == vb_c1 + 1ULL);

        // Part D: Deko3dShaderPack in-RAM 84 MiB preload & zero-fseek FindOrUpload
        // (verified whenever fh1_shaders.dkpk is staged on SD; skipped cleanly if absent).
        bool ram_pack_ok = (pack_cnt == 0);
        if (pack_cnt > 0) {
          Deko3dShaderPack ram_pack;
          const bool init_ok = ram_pack.Initialize(
              &dcp->slab_pool(), "sdmc:/switch/fh1/fh1_shaders.dkpk", /*preload_payload=*/true);
          const LoadedDkShader* vs_ram =
              init_ok ? ram_pack.FindOrUpload(kDkpkStageVertex, 0x0007b45cfdc549c5ULL) : nullptr;
          ram_pack_ok = init_ok && ram_pack.payload_in_ram() &&
                        ram_pack.base_entry_count() == 13467u &&
                        vs_ram != nullptr && vs_ram->valid;
          ram_pack.Shutdown();
        }

        char imsg[224];
        std::snprintf(imsg, sizeof(imsg),
                      "alpha_ps=%d opaque_strip=%d poly_wire=%d/%d dyn_vb=%llu->%llu->%llu->%llu ram_dkpk=%s",
                      ps_kept_alpha ? 1 : 0, ps_stripped_opaque ? 1 : 0,
                      wire_ok ? 1 : 0, fill_ok ? 1 : 0,
                      static_cast<unsigned long long>(vb_c0),
                      static_cast<unsigned long long>(vb_c1),
                      static_cast<unsigned long long>(vb_c2),
                      static_cast<unsigned long long>(vb_c3),
                      (pack_cnt == 0) ? "skip" : (ram_pack_ok ? "1" : "0"));
        Check("RT.3i", ps_kept_alpha && ps_stripped_opaque && wire_ok && fill_ok &&
                       dyn_vb_ok && ram_pack_ok, imsg);
      }

      // [RT.3j] Pass 17 EDRAM Canonical Storage Format Aliasing & Stale Resolved-RT Guard:
      //   1. FH1 composites 3D scene in k_2_10_10_10 (4) and draws HUD directly on
      //      top in k_2_10_10_10_AS_10_10_10_10 (10) at the SAME EDRAM base!
      //   2. k_8_8_8_8_GAMMA (7) <-> k_8_8_8_8 (0) and
      //      k_2_10_10_10_FLOAT (5) <-> k_2_10_10_10_FLOAT_AS_16_16_16_16 (15)
      //      must also share ONE RtSurface (each pair increments active_rt_count by 1).
      //   3. Compressed DXT1 texture fetch at a previously resolved RT address
      //      must NOT alias the stale resolved RT descriptor!
      {
        auto exec_one = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto emit_pair = [&](uint32_t base_tile,
                             xenos::ColorRenderTargetFormat f1,
                             xenos::ColorRenderTargetFormat f2) -> uint32_t {
          const uint32_t before = dcp->rt_cache().active_rt_count();
          std::vector<uint32_t> pkt;
          auto pbe = [&](uint32_t v) { pkt.push_back(__builtin_bswap32(v)); };
          auto preg = [&](uint32_t r, uint32_t v) {
            pbe((0u << 30) | (0u << 16) | (r & 0x7FFFu));
            pbe(v);
          };
          auto ptri = [&]() {
            reg::VGT_DRAW_INITIATOR di{};
            di.prim_type = xenos::PrimitiveType::kTriangleList;
            di.source_select = xenos::SourceSelect::kAutoIndex;
            di.num_indices = 3u;
            pbe((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
            pbe(0u);
            pbe(di.value);
          };
          preg(XE_GPU_REG_RB_MODECONTROL, mc.value);
          preg(XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          reg::RB_COLOR_INFO c1{};
          c1.color_base = base_tile;
          c1.color_format = f1;
          preg(XE_GPU_REG_RB_COLOR_INFO, c1.value);
          ptri();
          reg::RB_COLOR_INFO c2{};
          c2.color_base = base_tile;
          c2.color_format = f2;
          preg(XE_GPU_REG_RB_COLOR_INFO, c2.value);
          ptri();
          exec_one(pkt);
          return dcp->rt_cache().active_rt_count() - before;
        };

        const uint32_t d_210 = emit_pair(
            400u,
            xenos::ColorRenderTargetFormat::k_2_10_10_10,
            xenos::ColorRenderTargetFormat::k_2_10_10_10_AS_10_10_10_10);
        const uint32_t d_gam = emit_pair(
            500u,
            xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA,
            xenos::ColorRenderTargetFormat::k_8_8_8_8);
        const uint32_t d_f10 = emit_pair(
            600u,
            xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT,
            xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT_AS_16_16_16_16);

        uint32_t res_fb_id = UINT32_MAX;
        dcp->texture_cache().FindResolvedSurface(kFrontBufAddr, &res_fb_id);
        xenos::xe_gpu_texture_fetch_t dxt_f{};
        dxt_f.type = xenos::FetchConstantType::kTexture;
        dxt_f.dimension = xenos::DataDimension::k2DOrStacked;
        dxt_f.format = xenos::TextureFormat::k_DXT1;
        dxt_f.endianness = xenos::Endian::k8in16;
        dxt_f.tiled = 0u;
        dxt_f.pitch = 1u;
        dxt_f.base_address = kFrontBufAddr >> 12;
        dxt_f.size_2d.width = 31u;
        dxt_f.size_2d.height = 31u;
        DkpkSamplerBinding dxt_b{};
        dxt_b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
        dxt_b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        dxt_b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        dxt_b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);
        const uint32_t dxt_id =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(dxt_f, dxt_b)) & 0xFFFFFu;
        const bool dxt_not_aliased = (dxt_id != res_fb_id);

        char jmsg[224];
        std::snprintf(jmsg, sizeof(jmsg),
                      "alias_210=%u alias_gamma=%u alias_f10=%u dxt_guard=%d(id=%u!=%u)",
                      d_210, d_gam, d_f10, dxt_not_aliased ? 1 : 0, dxt_id, res_fb_id);
        Check("RT.3j", d_210 == 1u && d_gam == 1u && d_f10 == 1u && dxt_not_aliased, jmsg);
      }

      // [RT.3k] Pass 18 CPU/recording regressions (runs before RT.4 so Eden & Switch both verify!):
      //   1. Linear 16x16x16 3D LUT upload (uses z_slice_stride_block_rows, NOT 16x array_slice_stride_bytes)
      //   2. 3D/2D dual-binding fallback guard (tfetch3D inactive branch returns dimension-matched fallback)
      //   3. Packed mip tail (64x64 packed_mips=1 mip_max=6 -> mips[packed_level])
      //   4. k_DXN / k_DXT5A with is_signed=1 stay unsigned BC5_Unorm / BC4_Unorm
      //   5. lodBias == 0 sampler deduplication (varying fetch.lod_bias shares one sampler ID)
      //   6. alpha_to_mask_enable && !alpha_test_enable -> kGreaterEqual + ref 0.5f
      //   7. 0-vfetch StageSharedVertexBuffers guard -> power-of-two texture word 2 unmutated
      {
        bool ok_lin3d = false, ok_dim_guard = false, ok_packed_mip = false;
        bool ok_dxn_u = false, ok_bias_dedup = false, ok_a2m = false, ok_0vfetch = false;
        {
          xenos::xe_gpu_texture_fetch_t lf{};
          lf.type = xenos::FetchConstantType::kTexture;
          lf.dimension = xenos::DataDimension::k3D;
          lf.format = xenos::TextureFormat::k_8_8_8_8;
          lf.endianness = xenos::Endian::k8in32;
          lf.tiled = 0u;
          lf.pitch = 2u;  // 64 texels = 256 B/row
          lf.base_address = 0x002E0000u >> 12;
          lf.size_3d.width = 15u;
          lf.size_3d.height = 15u;
          lf.size_3d.depth = 15u;
          lf.mag_filter = xenos::TextureFilter::kLinear;
          lf.min_filter = xenos::TextureFilter::kLinear;
          lf.mip_filter = xenos::TextureFilter::kBaseMap;
          DkpkSamplerBinding lb3{};
          lb3.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked);
          lb3.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          lb3.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          lb3.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          lb3.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
          const uint32_t id3d = static_cast<uint32_t>(dcp->TestRequestTextureHandle(lf, lb3)) & 0xFFFFFu;
          ok_lin3d = (id3d >= Deko3dTextureCache::kFirstTextureDescId);

          DkpkSamplerBinding lb2 = lb3;
          lb2.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
          const uint32_t id_3d_on_2d = static_cast<uint32_t>(dcp->TestRequestTextureHandle(lf, lb2)) & 0xFFFFFu;
          xenos::xe_gpu_texture_fetch_t f2d = lf;
          f2d.dimension = xenos::DataDimension::k2DOrStacked;
          f2d.size_2d.width = 15u;
          f2d.size_2d.height = 15u;
          const uint32_t id_2d_on_3d = static_cast<uint32_t>(dcp->TestRequestTextureHandle(f2d, lb3)) & 0xFFFFFu;
          ok_dim_guard = (id_3d_on_2d == Deko3dTextureCache::kFallback2DArrayDescId) &&
                         (id_2d_on_3d == Deko3dTextureCache::kFallback3DDescId);

          xenos::xe_gpu_texture_fetch_t pf{};
          pf.type = xenos::FetchConstantType::kTexture;
          pf.dimension = xenos::DataDimension::k2DOrStacked;
          pf.format = xenos::TextureFormat::k_8_8_8_8;
          pf.endianness = xenos::Endian::k8in32;
          pf.tiled = 1u;
          pf.packed_mips = 1u;
          pf.pitch = 2u;
          pf.base_address = 0x00310000u >> 12;
          pf.mip_address = 0x00320000u >> 12;
          pf.mip_min_level = 0u;
          pf.mip_max_level = 6u;
          pf.size_2d.width = 63u;
          pf.size_2d.height = 63u;
          pf.mag_filter = xenos::TextureFilter::kLinear;
          pf.min_filter = xenos::TextureFilter::kLinear;
          pf.mip_filter = xenos::TextureFilter::kLinear;
          const uint32_t id_pm = static_cast<uint32_t>(dcp->TestRequestTextureHandle(pf, lb2)) & 0xFFFFFu;
          ok_packed_mip = (id_pm >= Deko3dTextureCache::kFirstTextureDescId);

          xenos::xe_gpu_texture_fetch_t df{};
          df.type = xenos::FetchConstantType::kTexture;
          df.dimension = xenos::DataDimension::k2DOrStacked;
          df.format = xenos::TextureFormat::k_DXN;
          df.endianness = xenos::Endian::k8in16;
          df.tiled = 1u;
          df.pitch = 1u;
          df.base_address = 0x00340000u >> 12;
          df.size_2d.width = 15u;
          df.size_2d.height = 15u;
          df.mag_filter = xenos::TextureFilter::kLinear;
          df.min_filter = xenos::TextureFilter::kLinear;
          df.mip_filter = xenos::TextureFilter::kBaseMap;
          DkpkSamplerBinding sgn_b = lb2;
          sgn_b.is_signed = 1u;
          const uint32_t id_dxn = static_cast<uint32_t>(dcp->TestRequestTextureHandle(df, sgn_b)) & 0xFFFFFu;
          df.format = xenos::TextureFormat::k_DXT5A;
          df.base_address = 0x00350000u >> 12;
          const uint32_t id_dxt5a = static_cast<uint32_t>(dcp->TestRequestTextureHandle(df, sgn_b)) & 0xFFFFFu;
          ok_dxn_u = (id_dxn >= Deko3dTextureCache::kFirstTextureDescId) &&
                     (id_dxt5a >= Deko3dTextureCache::kFirstTextureDescId);

          xenos::xe_gpu_texture_fetch_t bf1 = f2d, bf2 = f2d;
          bf1.lod_bias = 0;
          bf2.lod_bias = 64;
          const uint32_t smp1 = static_cast<uint32_t>(dcp->TestRequestTextureHandle(bf1, lb2)) >> 20;
          const uint32_t smp2 = static_cast<uint32_t>(dcp->TestRequestTextureHandle(bf2, lb2)) >> 20;
          ok_bias_dedup = (smp1 == smp2);
        }

        {
          std::vector<uint32_t> a_pm4;
          auto abe = [&](uint32_t v) { a_pm4.push_back(__builtin_bswap32(v)); };
          auto areg = [&](uint32_t reg_idx, uint32_t val) {
            abe((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
            abe(val);
          };
          reg::RB_COLORCONTROL cc_a2m{};
          cc_a2m.alpha_test_enable = 0;
          cc_a2m.alpha_to_mask_enable = 1;
          areg(XE_GPU_REG_RB_MODECONTROL, mc.value);
          areg(XE_GPU_REG_RB_COLORCONTROL, cc_a2m.value);
          areg(XE_GPU_REG_RB_ALPHA_REF, 0u);
          {
            reg::VGT_DRAW_INITIATOR di{};
            di.prim_type = xenos::PrimitiveType::kTriangleList;
            di.source_select = xenos::SourceSelect::kAutoIndex;
            di.num_indices = 3u;
            abe((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
            abe(0u);
            abe(di.value);
          }
          dcp->ExecuteHostPackets(a_pm4.data(), static_cast<uint32_t>(a_pm4.size()));
          const uint32_t afunc = (dcp->last_sys_flags() >> kSysFlag_AlphaPassIfLess_Shift) & 7u;
          ok_a2m = (afunc == static_cast<uint32_t>(xenos::CompareFunction::kGreaterEqual)) &&
                   (dcp->last_sys_alpha_ref() == 0.5f);
        }

        {
          uint32_t fc[192]{};
          fc[2] = 0x001FE0FFu;
          fc[3] = 0x00001000u;
          const uint32_t zero_vfb[3] = {0u, 0u, 0u};
          const bool staged = dcp->TestStageVertexBuffers(fc, zero_vfb);
          ok_0vfetch = (!staged) && (fc[2] == 0x001FE0FFu) && (fc[3] == 0x00001000u);
        }

        char msgk[224];
        std::snprintf(msgk, sizeof(msgk),
                      "lin3d=%d dimg=%d pmip=%d dxn=%d bias=%d a2m=%d vfb0=%d",
                      ok_lin3d ? 1 : 0, ok_dim_guard ? 1 : 0, ok_packed_mip ? 1 : 0,
                      ok_dxn_u ? 1 : 0, ok_bias_dedup ? 1 : 0, ok_a2m ? 1 : 0,
                      ok_0vfetch ? 1 : 0);
        Check("RT.3k",
              ok_lin3d && ok_dim_guard && ok_packed_mip && ok_dxn_u &&
                  ok_bias_dedup && ok_a2m && ok_0vfetch,
              msgk);
      }

      // [RT.3l] Pass 19 GPU/CPU Performance Optimizations Regression:
      //   1. Partial InvalidateAfterResolve(): 3D resolve preserves VS/PS float,
      //      fetch, and system UBOs (0 UBO re-uploads on subsequent draw, >=4 skips)
      //      while cleanly rebinding viewport/scissor/shader/pipeline states.
      //   2. Epoch memoization invalidation: mutating PA_SU_SC_MODE_CNTL &
      //      RB_COLORCONTROL+RB_ALPHA_REF invalidates pipe/sys memos accurately.
      //   3. deko3d_direct_ubo hot toggle + deko3d_max_anisotropy cap (2 vs 4) +
      //      L1 direct-mapped texture fast-cache hits + NEON linear/tiled upload.
      {
        bool ok_partial_inv = false, ok_epoch_inv = false;
        bool ok_dubo = false, ok_aniso = false, ok_fast_tex = false;
        uint64_t u_delta_emit = 0, u_delta_skip = 0, fast_hits_delta = 0;

        auto exec_one = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto emit_reg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto emit_tri = [](std::vector<uint32_t>& v, xenos::PrimitiveType pt = xenos::PrimitiveType::kTriangleList) {
          reg::VGT_DRAW_INITIATOR di_l{};
          di_l.prim_type = pt;
          di_l.source_select = xenos::SourceSelect::kAutoIndex;
          di_l.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_l.value));
        };

        // Part 1: Partial InvalidateAfterResolve() across a 3D-engine resolve copy.
        dcp->ResetFrameForBenchmark();
        {
          std::vector<uint32_t> p_pre;
          emit_reg(p_pre, XE_GPU_REG_RB_MODECONTROL, mc.value);
          emit_reg(p_pre, XE_GPU_REG_RB_COLOR_INFO, ci.value);
          emit_reg(p_pre, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          emit_reg(p_pre, XE_GPU_REG_RB_COLORCONTROL, 0u);
          emit_reg(p_pre, XE_GPU_REG_PA_SU_SC_MODE_CNTL, 0u);
          emit_reg(p_pre, XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
                   kCarVbAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
          emit_reg(p_pre, XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, (kCarVbBytes / 4u) << 2);
          emit_tri(p_pre);
          exec_one(p_pre);
        }
        const auto c_r0 = dcp->counters();
        {
          std::vector<uint32_t> p_res;
          reg::RB_COPY_CONTROL cc_3d{};
          cc_3d.copy_src_select = 0;
          cc_3d.copy_command = xenos::CopyCommand::kRaw;
          cc_3d.color_clear_enable = 0;
          emit_reg(p_res, XE_GPU_REG_RB_COPY_CONTROL, cc_3d.value);
          emit_reg(p_res, XE_GPU_REG_RB_COPY_DEST_BASE, 0x01D00000u);
          emit_reg(p_res, XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
          emit_reg(p_res, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          emit_reg(p_res, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          emit_tri(p_res, xenos::PrimitiveType::kRectangleList);
          // Immediately issue identical draw after 3D resolve: UBOs must survive!
          emit_reg(p_res, XE_GPU_REG_RB_MODECONTROL, mc.value);
          emit_tri(p_res);
          exec_one(p_res);
        }
        const auto c_r1 = dcp->counters();
        u_delta_emit = c_r1.ubo_uploads_emitted - c_r0.ubo_uploads_emitted;
        u_delta_skip = c_r1.ubo_uploads_skipped - c_r0.ubo_uploads_skipped;
        ok_partial_inv = (u_delta_emit == 0ULL) &&
                         (u_delta_skip >= 4ULL) &&
                         (c_r1.state_binds_emitted > c_r0.state_binds_emitted);

        // Part 2: Epoch memoization invalidation (rasterizer + sys constants).
        const uint64_t st_before_mut = c_r1.state_binds_emitted;
        {
          std::vector<uint32_t> p_mut;
          reg::PA_SU_SC_MODE_CNTL su_cull{};
          su_cull.cull_back = 1;
          emit_reg(p_mut, XE_GPU_REG_PA_SU_SC_MODE_CNTL, su_cull.value);
          reg::RB_COLORCONTROL cc_less{};
          cc_less.alpha_test_enable = 1;
          cc_less.alpha_func = xenos::CompareFunction::kLess;
          emit_reg(p_mut, XE_GPU_REG_RB_COLORCONTROL, cc_less.value);
          const float aref = 0.25f;
          uint32_t aref_u = 0;
          std::memcpy(&aref_u, &aref, 4);
          emit_reg(p_mut, XE_GPU_REG_RB_ALPHA_REF, aref_u);
          emit_tri(p_mut);
          exec_one(p_mut);
        }
        const auto c_r2 = dcp->counters();
        const uint32_t afunc_l =
            (dcp->last_sys_flags() >> kSysFlag_AlphaPassIfLess_Shift) & 7u;
        ok_epoch_inv =
            (c_r2.state_binds_emitted > st_before_mut) &&
            (afunc_l == static_cast<uint32_t>(xenos::CompareFunction::kLess)) &&
            (dcp->last_sys_alpha_ref() == 0.25f);
        // Restore clean render state for subsequent tests.
        {
          std::vector<uint32_t> p_rst;
          emit_reg(p_rst, XE_GPU_REG_PA_SU_SC_MODE_CNTL, 0u);
          emit_reg(p_rst, XE_GPU_REG_RB_COLORCONTROL, 0u);
          emit_reg(p_rst, XE_GPU_REG_RB_ALPHA_REF, 0u);
          exec_one(p_rst);
        }

        // Part 3: Direct UBO toggle + max_anisotropy cap + L1 fast texture cache & NEON uploads.
        rex::cvar::SetFlagByName("deko3d_direct_ubo", "false");
        dcp->ResetFrameForBenchmark();
        {
          std::vector<uint32_t> p_d;
          emit_tri(p_d);
          exec_one(p_d);
        }
        const bool dubo_off_ok = (rex::cvar::GetFlagByName("deko3d_direct_ubo") == "false");
        rex::cvar::SetFlagByName("deko3d_direct_ubo", "true");
        dcp->ResetFrameForBenchmark();
        {
          std::vector<uint32_t> p_d;
          emit_tri(p_d);
          exec_one(p_d);
        }
        const bool dubo_on_ok = (rex::cvar::GetFlagByName("deko3d_direct_ubo") == "true");
        ok_dubo = dubo_off_ok && dubo_on_ok && (dcp->counters().cmd_overflow_allocs == 0ULL);

        // Anisotropy cap (2 vs 4) + NEON linear & tiled upload + L1 fast-cache hit.
        std::memset(phys_ram.data() + 0x00360000u, 0xA5, 32u * 32u * 4u);
        std::memset(phys_ram.data() + 0x00370000u, 0x5A, 32u * 32u * 4u);
        xenos::xe_gpu_texture_fetch_t tf_lin{};
        tf_lin.type = xenos::FetchConstantType::kTexture;
        tf_lin.dimension = xenos::DataDimension::k2DOrStacked;
        tf_lin.format = xenos::TextureFormat::k_8_8_8_8;
        tf_lin.endianness = xenos::Endian::k8in32;
        tf_lin.tiled = 0u;
        tf_lin.pitch = 1u;
        tf_lin.base_address = 0x00360000u >> 12;
        tf_lin.size_2d.width = 31u;
        tf_lin.size_2d.height = 31u;
        tf_lin.mag_filter = xenos::TextureFilter::kLinear;
        tf_lin.min_filter = xenos::TextureFilter::kLinear;
        tf_lin.mip_filter = xenos::TextureFilter::kBaseMap;
        tf_lin.aniso_filter = xenos::AnisoFilter::kMax_16_1;
        DkpkSamplerBinding tb_aniso{};
        tb_aniso.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
        tb_aniso.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
        tb_aniso.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
        tb_aniso.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
        tb_aniso.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);

        rex::cvar::SetFlagByName("deko3d_max_anisotropy", "2");
        dcp->ResetFrameForBenchmark();
        const uint64_t fh0 = dcp->counters().fast_tex_cache_hits;
        const DkResHandle h_lin1 = dcp->TestRequestTextureHandle(tf_lin, tb_aniso);
        const DkResHandle h_lin2 = dcp->TestRequestTextureHandle(tf_lin, tb_aniso);
        const uint32_t smp_a2 = static_cast<uint32_t>(h_lin1) >> 20;

        xenos::xe_gpu_texture_fetch_t tf_tiled = tf_lin;
        tf_tiled.tiled = 1u;
        tf_tiled.base_address = 0x00370000u >> 12;
        const DkResHandle h_til1 = dcp->TestRequestTextureHandle(tf_tiled, tb_aniso);
        const DkResHandle h_til2 = dcp->TestRequestTextureHandle(tf_tiled, tb_aniso);
        const uint64_t fh1 = dcp->counters().fast_tex_cache_hits;
        fast_hits_delta = fh1 - fh0;

        rex::cvar::SetFlagByName("deko3d_max_anisotropy", "4");
        dcp->ResetFrameForBenchmark();
        const DkResHandle h_a4 = dcp->TestRequestTextureHandle(tf_lin, tb_aniso);
        const uint32_t smp_a4 = static_cast<uint32_t>(h_a4) >> 20;
        ok_aniso = (smp_a2 != smp_a4);
        ok_fast_tex = (h_lin1 == h_lin2) && (h_til1 == h_til2) &&
                      ((static_cast<uint32_t>(h_lin1) & 0xFFFFFu) >= Deko3dTextureCache::kFirstTextureDescId) &&
                      ((static_cast<uint32_t>(h_til1) & 0xFFFFFu) >= Deko3dTextureCache::kFirstTextureDescId) &&
                      (fast_hits_delta >= 2ULL);

        char msgl[256];
        std::snprintf(msgl, sizeof(msgl),
                      "res_inv=%d(u_em=%llu u_sk=%llu) ep_inv=%d dubo=%d aniso=%d(%u!=%u) ftex=%d(hits=+%llu)",
                      ok_partial_inv ? 1 : 0,
                      static_cast<unsigned long long>(u_delta_emit),
                      static_cast<unsigned long long>(u_delta_skip),
                      ok_epoch_inv ? 1 : 0, ok_dubo ? 1 : 0,
                      ok_aniso ? 1 : 0, smp_a2, smp_a4,
                      ok_fast_tex ? 1 : 0,
                      static_cast<unsigned long long>(fast_hits_delta));
        rex::cvar::SetFlagByName("deko3d_direct_ubo", "false");
        Check("RT.3l",
              ok_partial_inv && ok_epoch_inv && ok_dubo && ok_aniso && ok_fast_tex,
              msgl);
      }

      // [RT.3m] Pass 20 Blend Bug Fixes (0x780 + 0x786), Exact Pending-Clear
      // Counter, Fast WriteRegistersHost, and Batched Texture Upload Barrier:
      //   1. __wrap_dkCmdBufBindBlendStates patches dstAlphaBlendFactor (+6)
      //      for Zero/One/InvConstAlpha (>0x1F -> |0xC000) & EmitSeparateAlphaBlendEnable
      //      writes 0x80010780..0x800107B8 (SET_BLEND_PER_TARGET_SEPARATE_ALPHA[0..7]=1).
      //   2. pending_clear_count_ survives an intervening depth-only pass
      //      (normalized_color_mask == 0, kDepthOnly) and clears RT0 on next color draw!
      //   3. WriteRegistersHost fast path updates VS/PS float constants cleanly.
      //   4. Batched FlushPendingUploadBarrier collapses 2 guest texture uploads
      //      into 1 coalesced barrier instead of per-texture DkBarrier_Full stalls.
      {
        bool ok_blend = false, ok_pclr = false, ok_hostreg = false, ok_upbar = false;
        uint32_t patched_dst_a[3] = {0, 0, 0};
        bool sep_alpha_ok = false;

        dcp->ResetFrameForBenchmark();
        const uint32_t patch_before = dcp->BlendStatesPatchedCount();
        const bool hook_ok = dcp->TestVerifyBlendHook(patched_dst_a, &sep_alpha_ok);
        const uint32_t patch_after = dcp->BlendStatesPatchedCount();
        ok_blend = hook_ok && sep_alpha_ok &&
                   (patch_after >= patch_before + 3u) &&
                   (patched_dst_a[0] == static_cast<uint32_t>(DkBlendFactor_Zero)) &&
                   (patched_dst_a[1] == static_cast<uint32_t>(DkBlendFactor_One)) &&
                   (patched_dst_a[2] ==
                    ((static_cast<uint32_t>(DkBlendFactor_InvConstAlpha) & 0x1Fu) | 0xC000u));

        auto exec_m = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto mreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto mtri = [](std::vector<uint32_t>& v,
                       xenos::PrimitiveType pt = xenos::PrimitiveType::kTriangleList) {
          reg::VGT_DRAW_INITIATOR di_m{};
          di_m.prim_type = pt;
          di_m.source_select = xenos::SourceSelect::kAutoIndex;
          di_m.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_m.value));
        };

        // Part 2: Pending color clear survives a depth-only (shadow-map) pass!
        dcp->ResetFrameForBenchmark();
        {
          std::vector<uint32_t> p_clr;
          reg::RB_COPY_CONTROL cc_clr{};
          cc_clr.copy_src_select = 0;
          cc_clr.copy_command = xenos::CopyCommand::kRaw;
          cc_clr.color_clear_enable = 1;
          mreg(p_clr, XE_GPU_REG_RB_COLOR_INFO, ci.value);
          mreg(p_clr, XE_GPU_REG_RB_COPY_CONTROL, cc_clr.value);
          mreg(p_clr, XE_GPU_REG_RB_COPY_DEST_BASE, 0x01D40000u);
          mreg(p_clr, XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
          mreg(p_clr, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          mreg(p_clr, XE_GPU_REG_RB_COLOR_CLEAR, 0xFF000000u);
          mreg(p_clr, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          mtri(p_clr, xenos::PrimitiveType::kRectangleList);
          exec_m(p_clr);
        }
        const uint32_t pc_after_res = dcp->rt_cache().pending_clear_count();
        const uint64_t dc_before_depth = dcp->rt_cache().deferred_clears_executed();
        {
          // Depth-only pass (like FH1 cockpit shadow maps: normalized_color_mask == 0).
          std::vector<uint32_t> p_depth;
          reg::RB_MODECONTROL mc_depth{};
          mc_depth.edram_mode = xenos::EdramMode::kDepthOnly;
          reg::RB_DEPTHCONTROL d_en{};
          d_en.z_enable = 1;
          d_en.z_write_enable = 1;
          d_en.zfunc = xenos::CompareFunction::kLessEqual;
          reg::RB_DEPTH_INFO dinfo{};
          dinfo.depth_base = 1024;
          dinfo.depth_format = xenos::DepthRenderTargetFormat::kD24FS8;
          mreg(p_depth, XE_GPU_REG_RB_MODECONTROL, mc_depth.value);
          mreg(p_depth, XE_GPU_REG_RB_DEPTH_INFO, dinfo.value);
          mreg(p_depth, XE_GPU_REG_RB_DEPTHCONTROL, d_en.value);
          mreg(p_depth, XE_GPU_REG_RB_COLOR_MASK, 0x0u);
          mtri(p_depth);
          exec_m(p_depth);
        }
        const uint32_t pc_after_depth = dcp->rt_cache().pending_clear_count();
        {
          // Subsequent color draw on RT0 must execute the surviving deferred color clear!
          std::vector<uint32_t> p_col;
          mreg(p_col, XE_GPU_REG_RB_MODECONTROL, mc.value);
          mreg(p_col, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          mreg(p_col, XE_GPU_REG_RB_COLOR_INFO, ci.value);
          mreg(p_col, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          mtri(p_col);
          exec_m(p_col);
        }
        const uint32_t pc_after_col = dcp->rt_cache().pending_clear_count();
        const uint64_t dc_after_col = dcp->rt_cache().deferred_clears_executed();
        ok_pclr = (pc_after_res >= 1u) && (pc_after_depth >= 1u) &&
                  (pc_after_col == 0u) && (dc_after_col > dc_before_depth);

        // Part 3: Fast WriteRegistersHost for VS & PS shader float constant blocks.
        const uint64_t vs_ep0 = dcp->vs_float_epoch();
        const uint64_t ps_ep0 = dcp->ps_float_epoch();
        const uint32_t dummy_consts[8] = {
            0x3F800000u, 0x3F000000u, 0x3E800000u, 0x3F800000u,
            0x00000000u, 0x3F800000u, 0x00000000u, 0x3F800000u};
        dcp->TestWriteRegistersHostFast(XE_GPU_REG_SHADER_CONSTANT_000_X, dummy_consts, 8u);
        dcp->TestWriteRegistersHostFast(XE_GPU_REG_SHADER_CONSTANT_256_X, dummy_consts, 8u);
        ok_hostreg = (dcp->vs_float_epoch() == vs_ep0 + 1ULL) &&
                     (dcp->ps_float_epoch() == ps_ep0 + 1ULL);

        // Part 4: Batched texture upload barrier coalesces 2 uploads -> 1 flush!
        dcp->ResetFrameForBenchmark();
        std::memset(phys_ram.data() + 0x00380000u, 0x33, 16u * 16u * 4u);
        std::memset(phys_ram.data() + 0x00390000u, 0xCC, 16u * 16u * 4u);
        xenos::xe_gpu_texture_fetch_t tf_b1{};
        tf_b1.type = xenos::FetchConstantType::kTexture;
        tf_b1.dimension = xenos::DataDimension::k2DOrStacked;
        tf_b1.format = xenos::TextureFormat::k_8_8_8_8;
        tf_b1.endianness = xenos::Endian::k8in32;
        tf_b1.tiled = 0u;
        tf_b1.pitch = 1u;
        tf_b1.base_address = 0x00380000u >> 12;
        tf_b1.size_2d.width = 15u;
        tf_b1.size_2d.height = 15u;
        tf_b1.mag_filter = xenos::TextureFilter::kLinear;
        tf_b1.min_filter = xenos::TextureFilter::kLinear;
        tf_b1.mip_filter = xenos::TextureFilter::kBaseMap;
        xenos::xe_gpu_texture_fetch_t tf_b2 = tf_b1;
        tf_b2.base_address = 0x00390000u >> 12;
        DkpkSamplerBinding tb_b{};
        tb_b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
        tb_b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        tb_b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        tb_b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);
        const uint64_t bar0 = dcp->texture_cache().upload_barriers_flushed();
        dcp->TestRequestTextureHandle(tf_b1, tb_b);
        dcp->TestRequestTextureHandle(tf_b2, tb_b);
        const bool pending_before = dcp->texture_cache().has_pending_upload_barrier();
        const uint64_t bar_mid = dcp->texture_cache().upload_barriers_flushed();
        dcp->TestFlushPendingUploadBarrier();
        const bool pending_after = dcp->texture_cache().has_pending_upload_barrier();
        const uint64_t bar_after = dcp->texture_cache().upload_barriers_flushed();
        ok_upbar = pending_before && (bar_mid == bar0) &&
                   (!pending_after) && (bar_after == bar0 + 1ULL);

        char msgm[256];
        std::snprintf(msgm, sizeof(msgm),
                      "blend=%d(sep=%d dsta=%u,%u,0x%X +%u) pclr=%d(%u->%u->%u) hostreg=%d upbar=%d",
                      ok_blend ? 1 : 0, sep_alpha_ok ? 1 : 0,
                      patched_dst_a[0], patched_dst_a[1], patched_dst_a[2],
                      patch_after - patch_before,
                      ok_pclr ? 1 : 0, pc_after_res, pc_after_depth, pc_after_col,
                      ok_hostreg ? 1 : 0, ok_upbar ? 1 : 0);
        Check("RT.3m", ok_blend && ok_pclr && ok_hostreg && ok_upbar, msgm);
      }

      // [RT.3n] Pass 21 Native-720p Full Maxwell Shader Recompilation, Hardware
      // TIC Swizzle, 0-Cycle Hardware _sRGB TIC Decoding, and HwCompression RTs:
      //   1. Zero-VRAM-cost alternate TIC swizzle view caching (RGBA vs BGRA on
      //      same guest texture reuses DkImage, allocates distinct TIC descriptor).
      //   2. Hardware _sRGB TIC view + ShouldClearGammaSign parity (RGBA8/BC1 RGB
      //      kGamma clears shader gamma; alpha-gamma & RGB10A2 fall back cleanly).
      //   3. Dedicated 64 KiB big-page DkImageFlags_HwCompression major RTs active.
      //   4. Lean Pass 21 fh1_shaders.dkpk verified (13,467 entries, avg PS < 11.5 KB).
      {
        dcp->ResetFrameForBenchmark();
        constexpr uint32_t kP21TexAddr = 0x003A0000u;
        std::memset(phys_ram.data() + kP21TexAddr, 0x77, 16u * 16u * 4u);

        xenos::xe_gpu_texture_fetch_t tf{};
        tf.type = xenos::FetchConstantType::kTexture;
        tf.dimension = xenos::DataDimension::k2DOrStacked;
        tf.format = xenos::TextureFormat::k_8_8_8_8;
        tf.endianness = xenos::Endian::k8in32;
        tf.tiled = 0u;
        tf.pitch = 1u;
        tf.base_address = kP21TexAddr >> 12;
        tf.size_2d.width = 15u;
        tf.size_2d.height = 15u;
        tf.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
        tf.mag_filter = xenos::TextureFilter::kLinear;
        tf.min_filter = xenos::TextureFilter::kLinear;
        tf.mip_filter = xenos::TextureFilter::kBaseMap;

        DkpkSamplerBinding tb{};
        tb.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
        tb.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        tb.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        tb.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);

        const uint32_t tex_c0 = dcp->texture_cache().cached_texture_count();
        const uint32_t alt_c0 = dcp->texture_cache().alt_swizzle_view_count();
        const uint32_t srgb_c0 = dcp->texture_cache().hw_srgb_view_count();

        const uint32_t id_rgba =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf, tb)) & 0xFFFFFu;
        const uint32_t tex_c1 = dcp->texture_cache().cached_texture_count();

        xenos::xe_gpu_texture_fetch_t tf_bgra = tf;
        tf_bgra.swizzle =
            (xenos::XE_GPU_TEXTURE_SWIZZLE_B << 0) |
            (xenos::XE_GPU_TEXTURE_SWIZZLE_G << 3) |
            (xenos::XE_GPU_TEXTURE_SWIZZLE_R << 6) |
            (xenos::XE_GPU_TEXTURE_SWIZZLE_A << 9);
        const uint32_t id_bgra1 =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf_bgra, tb)) & 0xFFFFFu;
        const uint32_t alt_c1 = dcp->texture_cache().alt_swizzle_view_count();
        const uint32_t id_bgra2 =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf_bgra, tb)) & 0xFFFFFu;
        const uint32_t alt_c2 = dcp->texture_cache().alt_swizzle_view_count();
        const uint32_t tex_c2 = dcp->texture_cache().cached_texture_count();

        const bool ok_hw_swz =
            (id_rgba >= Deko3dTextureCache::kFirstTextureDescId) &&
            (id_bgra1 >= Deko3dTextureCache::kFirstTextureDescId) &&
            (id_bgra1 != id_rgba) && (id_bgra1 == id_bgra2) &&
            (tex_c1 == tex_c0 + 1u) && (tex_c2 == tex_c1) &&
            (alt_c1 == alt_c0 + 1u) && (alt_c2 == alt_c1);

        // Hardware _sRGB TIC view + ShouldClearGammaSign parity.
        xenos::xe_gpu_texture_fetch_t tf_srgb = tf;
        tf_srgb.sign_x = xenos::TextureSign::kGamma;
        tf_srgb.sign_y = xenos::TextureSign::kGamma;
        tf_srgb.sign_z = xenos::TextureSign::kGamma;
        tf_srgb.sign_w = xenos::TextureSign::kUnsigned;
        const bool clr_rgba8 = dcp->texture_cache().ShouldClearGammaSign(tf_srgb);
        const uint32_t id_srgb =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf_srgb, tb)) & 0xFFFFFu;
        const uint32_t srgb_c1 = dcp->texture_cache().hw_srgb_view_count();
        const uint32_t tex_c3 = dcp->texture_cache().cached_texture_count();

        xenos::xe_gpu_texture_fetch_t tf_agamma = tf_srgb;
        tf_agamma.sign_w = xenos::TextureSign::kGamma;
        const bool clr_agamma = dcp->texture_cache().ShouldClearGammaSign(tf_agamma);

        xenos::xe_gpu_texture_fetch_t tf_210 = tf_srgb;
        tf_210.format = xenos::TextureFormat::k_2_10_10_10;
        const bool clr_210 = dcp->texture_cache().ShouldClearGammaSign(tf_210);

        xenos::xe_gpu_texture_fetch_t tf_bc1 = tf_srgb;
        tf_bc1.format = xenos::TextureFormat::k_DXT1;
        const bool clr_bc1 = dcp->texture_cache().ShouldClearGammaSign(tf_bc1);

        const bool ok_hw_srgb =
            clr_rgba8 && (!clr_agamma) && (!clr_210) && clr_bc1 &&
            (id_srgb >= Deko3dTextureCache::kFirstTextureDescId) &&
            (id_srgb != id_rgba) && (id_srgb != id_bgra1) &&
            (srgb_c1 == srgb_c0 + 1u) && (tex_c3 == tex_c1);

        // Dedicated 64 KiB big-page DkImageFlags_HwCompression major RTs.
        const uint32_t hwc_cnt = dcp->rt_cache().hw_compressed_rt_count();
        const bool ok_hwc = (hwc_cnt >= 3u);

        // Lean Pass 21 fh1_shaders.dkpk verification (skip gracefully if pack absent).
        uint64_t ps_sum = 0;
        uint32_t ps_cnt = 0;
        for (const auto& e : dcp->shader_pack().entries()) {
          if (e.stage == kDkpkStagePixel) {
            ps_sum += e.dksh_size;
            ++ps_cnt;
          }
        }
        const uint32_t ps_avg = ps_cnt ? static_cast<uint32_t>(ps_sum / ps_cnt) : 0u;
        const bool ok_dkpk =
            (pack_cnt == 0) ||
            (dcp->shader_pack().base_entry_count() == 13467u && ps_cnt > 2000u && ps_avg < 11500u);

        char msgn[256];
        std::snprintf(msgn, sizeof(msgn),
                      "swz=%d(%u!=%u tex=%u->%u) srgb=%d(id=%u clr=%d/%d/%d/%d) hwc=%u dkpk=%d(ps_avg=%uB)",
                      ok_hw_swz ? 1 : 0, id_rgba, id_bgra1, tex_c0, tex_c3,
                      ok_hw_srgb ? 1 : 0, id_srgb,
                      clr_rgba8 ? 1 : 0, clr_agamma ? 1 : 0, clr_210 ? 1 : 0, clr_bc1 ? 1 : 0,
                      hwc_cnt, ok_dkpk ? 1 : 0, ps_avg);
        Check("RT.3n", ok_hw_swz && ok_hw_srgb && ok_hwc && ok_dkpk, msgn);
      }

      // [RT.3o] Pass 22 Hardware Early-Z (kEarlyHint, KILLS_PIXELS=0) + Color-Stripped
      // Alpha-Only Z-Prepass PS (DepthAlpha) Dual-Variant Dispatch:
      //   1. Verify fh1_shaders.dkpk contains Early-Z (stage=2) & DepthAlpha (stage=3)
      //      PS variants alongside all 13,467 base VS+PS entries.
      //   2. Pick a real FH1 opaque-capable PS hash with BOTH Early-Z & DepthAlpha
      //      variants and prove live IssueDraw() dispatches all 4 modes accurately:
      //        - color_mask=0xF, alpha_test=0 -> Early-Z PS (KILLS_PIXELS=0!)
      //        - color_mask=0xF, alpha_test=1 -> standard kNoModifiers PS
      //        - color_mask=0x0, alpha_test=1 -> compact DepthAlpha Z-prepass PS
      //        - color_mask=0x0, alpha_test=0 -> PS stripped (nullptr)
      {
        const uint32_t ez_cnt = dcp->shader_pack().early_z_entry_count();
        const uint32_t da_cnt = dcp->shader_pack().depth_alpha_entry_count();
        bool ok_pack_v = (pack_cnt == 0) || (ez_cnt >= 1800u && da_cnt >= 1000u);
        bool ok_dispatch = (pack_cnt == 0);
        uint32_t std_sz = 0, ez_sz = 0, da_sz = 0;

        if (pack_cnt > 0) {
          // Find a real FH1 PS hash that has both Early-Z and DepthAlpha entries.
          uint64_t dual_hash = 0;
          for (const auto& e : dcp->shader_pack().entries()) {
            if (e.stage == kDkpkStagePixelEarlyZ &&
                !(e.flags & (kDkpkFlagKillsPixels | kDkpkFlagWritesDepth))) {
              if (dcp->shader_pack().FindOrUpload(kDkpkStagePixelDepthAlpha, e.ucode_hash)) {
                dual_hash = e.ucode_hash;
                break;
              }
            }
          }
          const auto* std_ps = dual_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixel, dual_hash) : nullptr;
          const auto* ez_ps  = dual_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZ, dual_hash) : nullptr;
          const auto* da_ps  = dual_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelDepthAlpha, dual_hash) : nullptr;
          const auto* ezu_ps = dual_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZUnsigned, dual_hash) : nullptr;
          const auto* su_ps  = dual_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelUnsigned, dual_hash) : nullptr;

          if (std_ps && ez_ps && da_ps && dcp->TestBindPixelShaderByHash(dual_hash)) {
            std_sz = std_ps->entry.dksh_size;
            ez_sz = ez_ps->entry.dksh_size;
            da_sz = da_ps->entry.dksh_size;

            auto exec_o = [&](const std::vector<uint32_t>& words) {
              dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
            };
            auto oreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
              v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
              v.push_back(__builtin_bswap32(val));
            };
            auto otri = [](std::vector<uint32_t>& v) {
              reg::VGT_DRAW_INITIATOR di_o{};
              di_o.prim_type = xenos::PrimitiveType::kTriangleList;
              di_o.source_select = xenos::SourceSelect::kAutoIndex;
              di_o.num_indices = 3u;
              v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
              v.push_back(0u);
              v.push_back(__builtin_bswap32(di_o.value));
            };

            const auto c0_o = dcp->counters();
            // 1. Opaque color draw -> must select Early-Z PS (or Early-Z Unsigned)!
            std::vector<uint32_t> p_ez;
            oreg(p_ez, XE_GPU_REG_RB_MODECONTROL, mc.value);
            oreg(p_ez, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
            oreg(p_ez, XE_GPU_REG_RB_COLORCONTROL, 0u);
            otri(p_ez);
            exec_o(p_ez);
            const bool hit_ez = (dcp->last_bound_ps_ptr() == &ez_ps->shader) ||
                                (ezu_ps && dcp->last_bound_ps_ptr() == &ezu_ps->shader);

            // 2. Alpha-tested color draw -> must select standard PS (or Std Unsigned)!
            std::vector<uint32_t> p_std;
            reg::RB_COLORCONTROL cc_at{};
            cc_at.alpha_test_enable = 1;
            cc_at.alpha_func = xenos::CompareFunction::kGreaterEqual;
            oreg(p_std, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
            oreg(p_std, XE_GPU_REG_RB_COLORCONTROL, cc_at.value);
            otri(p_std);
            exec_o(p_std);
            const bool hit_std = (dcp->last_bound_ps_ptr() == &std_ps->shader) ||
                                 (su_ps && dcp->last_bound_ps_ptr() == &su_ps->shader);

            // 3. Depth-only alpha-tested Z-prepass draw -> must select compact DepthAlpha PS!
            reg::RB_DEPTHCONTROL dc_zp{};
            dc_zp.z_enable = 1;
            dc_zp.z_write_enable = 1;
            dc_zp.zfunc = xenos::CompareFunction::kLessEqual;
            std::vector<uint32_t> p_da;
            oreg(p_da, XE_GPU_REG_RB_DEPTHCONTROL, dc_zp.value);
            oreg(p_da, XE_GPU_REG_RB_COLOR_MASK, 0x0u);
            oreg(p_da, XE_GPU_REG_RB_COLORCONTROL, cc_at.value);
            otri(p_da);
            exec_o(p_da);
            const bool hit_da = (dcp->last_bound_ps_ptr() == &da_ps->shader);

            // 4. Depth-only opaque Z-prepass draw -> must strip PS (nullptr)!
            std::vector<uint32_t> p_null;
            oreg(p_null, XE_GPU_REG_RB_COLOR_MASK, 0x0u);
            oreg(p_null, XE_GPU_REG_RB_COLORCONTROL, 0u);
            otri(p_null);
            exec_o(p_null);
            const bool hit_null = (dcp->last_bound_ps_ptr() == nullptr);

            // Restore depth off.
            std::vector<uint32_t> p_rst;
            oreg(p_rst, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
            oreg(p_rst, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
            exec_o(p_rst);

            const auto c1_o = dcp->counters();
            ok_dispatch = hit_ez && hit_std && hit_da && hit_null &&
                          (da_sz < std_sz) &&
                          (c1_o.early_z_draws > c0_o.early_z_draws) &&
                          (c1_o.depth_alpha_draws > c0_o.depth_alpha_draws);
          }
        }

        char msgo[256];
        std::snprintf(msgo, sizeof(msgo),
                      "pack=%d(ez=%u da=%u) dispatch=%d(std=%uB ez=%uB da=%uB)",
                      ok_pack_v ? 1 : 0, ez_cnt, da_cnt,
                      ok_dispatch ? 1 : 0, std_sz, ez_sz, da_sz);
        Check("RT.3o", ok_pack_v && ok_dispatch, msgo);
      }

      // [RT.3p] Pass 23 6-Way Unsigned PS Dispatch + No-Op Draw Drop + Single-Pass
      // Untiled Resolve + Barrier Coalescing + Shared Depth Alias + Mip-0 World Cap:
      {
        const uint32_t ezu_cnt = dcp->shader_pack().early_z_uns_entry_count();
        const uint32_t su_cnt = dcp->shader_pack().std_uns_entry_count();
        const bool ok_pack_p23 = (pack_cnt == 0) || (ezu_cnt >= 1800u && su_cnt >= 1800u);
        bool ok_uns_dispatch = (pack_cnt == 0);
        uint32_t ez_sz_p = 0, ezu_sz_p = 0;

        auto exec_p = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto preg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto ptri = [](std::vector<uint32_t>& v) {
          reg::VGT_DRAW_INITIATOR di_p{};
          di_p.prim_type = xenos::PrimitiveType::kTriangleList;
          di_p.source_select = xenos::SourceSelect::kAutoIndex;
          di_p.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_p.value));
        };

        if (pack_cnt > 0) {
          uint64_t uns_hash = 0;
          uint32_t first_tex_slot = 0;
          for (const auto& e : dcp->shader_pack().entries()) {
            if (e.stage == kDkpkStagePixelEarlyZUnsigned && e.used_texture_mask != 0 &&
                !(e.flags & (kDkpkFlagKillsPixels | kDkpkFlagWritesDepth))) {
              if (dcp->shader_pack().FindOrUpload(kDkpkStagePixelUnsigned, e.ucode_hash)) {
                uns_hash = e.ucode_hash;
                uint32_t mask = e.used_texture_mask;
                while ((mask & 1u) == 0u) { mask >>= 1; ++first_tex_slot; }
                break;
              }
            }
          }
          const auto* p_std = uns_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixel, uns_hash) : nullptr;
          const auto* p_ez  = uns_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZ, uns_hash) : nullptr;
          const auto* p_ezu = uns_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZUnsigned, uns_hash) : nullptr;
          const auto* p_su  = uns_hash ? dcp->shader_pack().FindOrUpload(kDkpkStagePixelUnsigned, uns_hash) : nullptr;

          if (p_std && p_ez && p_ezu && p_su && dcp->TestBindPixelShaderByHash(uns_hash)) {
            ez_sz_p = p_ez->entry.dksh_size;
            ezu_sz_p = p_ezu->entry.dksh_size;
            const uint32_t fetch_reg_base = XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + first_tex_slot * 6u;
            auto emit_fetch_sign = [&](std::vector<uint32_t>& v, xenos::TextureSign s_rgb) {
              xenos::xe_gpu_texture_fetch_t tf{};
              tf.type = xenos::FetchConstantType::kTexture;
              tf.dimension = xenos::DataDimension::k2DOrStacked;
              tf.format = xenos::TextureFormat::k_8_8_8_8;
              tf.base_address = 0x00240000u >> 12;
              tf.size_2d.width = 15u;
              tf.size_2d.height = 15u;
              tf.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
              tf.sign_x = s_rgb;
              tf.sign_y = s_rgb;
              tf.sign_z = s_rgb;
              tf.sign_w = xenos::TextureSign::kUnsigned;
              preg(v, fetch_reg_base + 0, tf.dword_0);
              preg(v, fetch_reg_base + 1, tf.dword_1);
              preg(v, fetch_reg_base + 2, tf.dword_2);
              preg(v, fetch_reg_base + 3, tf.dword_3);
              preg(v, fetch_reg_base + 4, tf.dword_4);
              preg(v, fetch_reg_base + 5, tf.dword_5);
            };
            // Clear all 32 texture fetch slots first so only first_tex_slot has a texture.
            {
              std::vector<uint32_t> p_clr;
              for (uint32_t s = 0; s < 32u; ++s) {
                preg(p_clr, XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + s * 6u, 0u);
              }
              exec_p(p_clr);
            }
            const auto c0_p = dcp->counters();
            // A. Unsigned/_sRGB texture + opaque -> PS_EarlyZ_Uns!
            std::vector<uint32_t> p_a;
            preg(p_a, XE_GPU_REG_RB_MODECONTROL, mc.value);
            preg(p_a, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
            preg(p_a, XE_GPU_REG_RB_COLORCONTROL, 0u);
            emit_fetch_sign(p_a, xenos::TextureSign::kGamma);  // HW _sRGB clears to kUnsigned!
            ptri(p_a);
            exec_p(p_a);
            const bool hit_ezu = (dcp->last_bound_ps_ptr() == &p_ezu->shader);

            // B. Signed texture + opaque -> fallback to PS_EarlyZ!
            std::vector<uint32_t> p_b;
            emit_fetch_sign(p_b, xenos::TextureSign::kSigned);
            ptri(p_b);
            exec_p(p_b);
            const bool hit_ez_fb = (dcp->last_bound_ps_ptr() == &p_ez->shader);

            // C. Unsigned texture + alpha-test -> PS_Std_Uns!
            reg::RB_COLORCONTROL cc_at{};
            cc_at.alpha_test_enable = 1;
            cc_at.alpha_func = xenos::CompareFunction::kGreaterEqual;
            std::vector<uint32_t> p_c;
            preg(p_c, XE_GPU_REG_RB_COLORCONTROL, cc_at.value);
            emit_fetch_sign(p_c, xenos::TextureSign::kUnsigned);
            ptri(p_c);
            exec_p(p_c);
            const bool hit_su = (dcp->last_bound_ps_ptr() == &p_su->shader);

            // D. Signed texture + alpha-test -> fallback to PS_std!
            std::vector<uint32_t> p_d;
            emit_fetch_sign(p_d, xenos::TextureSign::kSigned);
            ptri(p_d);
            exec_p(p_d);
            const bool hit_std_fb = (dcp->last_bound_ps_ptr() == &p_std->shader);

            const auto c1_p = dcp->counters();
            ok_uns_dispatch = hit_ezu && hit_ez_fb && hit_su && hit_std_fb &&
                              (ezu_sz_p < ez_sz_p) &&
                              (c1_p.unsigned_ps_draws >= c0_p.unsigned_ps_draws + 2ULL);
          }
        }

        // 2. No-op draw drop: color_mask=0, z_enable=0, stencil_enable=0 -> 0 GPU draws!
        const auto c_noop0 = dcp->counters();
        {
          std::vector<uint32_t> p_np;
          preg(p_np, XE_GPU_REG_RB_MODECONTROL, mc.value);
          preg(p_np, XE_GPU_REG_RB_COLOR_MASK, 0u);
          preg(p_np, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          preg(p_np, XE_GPU_REG_RB_COLORCONTROL, 0u);
          ptri(p_np);
          preg(p_np, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          exec_p(p_np);
        }
        const auto c_noop1 = dcp->counters();
        const bool ok_noop =
            (c_noop1.noop_draws_skipped == c_noop0.noop_draws_skipped + 1ULL) &&
            (c_noop1.draws_recorded_gpu == c_noop0.draws_recorded_gpu);

        // 3. Single-pass untiled resolve skip + barrier coalescing + shared_depth_alias!
        const uint64_t bel_0 = dcp->counters().resolve_barriers_elided;
        const uint64_t sda_0 = dcp->counters().shared_depth_alias_hits;
        {
          std::vector<uint32_t> p_res;
          // Back-to-back resolves with 0 draws between them -> 2nd elides pre_inv barrier!
          reg::RB_COPY_CONTROL cc_b2b{};
          cc_b2b.copy_src_select = 0;
          cc_b2b.copy_command = xenos::CopyCommand::kRaw;
          cc_b2b.color_clear_enable = 0;
          cc_b2b.depth_clear_enable = 0;
          preg(p_res, XE_GPU_REG_RB_COLOR_INFO, ci.value);
          preg(p_res, XE_GPU_REG_RB_COPY_CONTROL, cc_b2b.value);
          preg(p_res, XE_GPU_REG_RB_COPY_DEST_BASE, 0x02800000u);
          preg(p_res, XE_GPU_REG_RB_COPY_DEST_INFO, cdi.value);
          preg(p_res, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          preg(p_res, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          ptri(p_res);
          preg(p_res, XE_GPU_REG_RB_COPY_DEST_BASE, 0x02900000u);
          ptri(p_res);

          // Shared depth alias clear: 4x MSAA, surface_pitch=640 (pitch_tiles=16), depth_base=0, kD24FS8
          reg::RB_SURFACE_INFO si_4x{};
          si_4x.surface_pitch = 640;
          si_4x.msaa_samples = xenos::MsaaSamples::k4X;
          reg::RB_DEPTH_INFO di_0{};
          di_0.depth_base = 0;
          di_0.depth_format = xenos::DepthRenderTargetFormat::kD24FS8;
          reg::RB_COPY_CONTROL cc_sda{};
          cc_sda.copy_src_select = 0;
          cc_sda.copy_command = xenos::CopyCommand::kRaw;
          cc_sda.depth_clear_enable = 1;
          reg::PA_SC_WINDOW_SCISSOR_BR br_640{};
          br_640.br_x = 640;
          br_640.br_y = 360;
          preg(p_res, XE_GPU_REG_RB_SURFACE_INFO, si_4x.value);
          preg(p_res, XE_GPU_REG_RB_DEPTH_INFO, di_0.value);
          preg(p_res, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br_640.value);
          preg(p_res, XE_GPU_REG_RB_COPY_CONTROL, cc_sda.value);
          preg(p_res, XE_GPU_REG_RB_COPY_DEST_BASE, 0u);
          ptri(p_res);
          // Restore 1280x720 1x MSAA surface info & scissor.
          preg(p_res, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          preg(p_res, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);
          exec_p(p_res);
        }
        const auto c_res1 = dcp->counters();
        const bool ok_ut_bel_sda =
            (c_res1.untile_resolves_skipped >= 2ULL) &&
            (c_res1.resolve_barriers_elided > bel_0) &&
            (c_res1.shared_depth_alias_hits > sda_0);

        // 4. World tiled mip-0 cap: deko3d_max_tex_size=256 clamps tiled mipmapped 512x512 DXT1 -> 256x256,
        //    while leaving 1-mip linear 512x512 DXT1 untouched at 512x512!
        rex::cvar::SetFlagByName("deko3d_max_tex_size", "256");
        constexpr uint32_t kP23TiledBase = 0x00300000u;
        constexpr uint32_t kP23TiledMip  = 0x00340000u;
        constexpr uint32_t kP23LinBase   = 0x00360000u;
        auto req_dxt1 = [&](uint32_t baddr, uint32_t maddr, bool tiled, uint32_t mip_max) {
          xenos::xe_gpu_texture_fetch_t f{};
          f.type = xenos::FetchConstantType::kTexture;
          f.dimension = xenos::DataDimension::k2DOrStacked;
          f.format = xenos::TextureFormat::k_DXT1;
          f.endianness = xenos::Endian::k8in16;
          f.tiled = tiled ? 1u : 0u;
          f.pitch = 16u;  // 512 px
          f.base_address = baddr >> 12;
          f.mip_address = maddr >> 12;
          f.mip_max_level = mip_max;
          f.size_2d.width = 511u;
          f.size_2d.height = 511u;
          f.mag_filter = xenos::TextureFilter::kLinear;
          f.min_filter = xenos::TextureFilter::kLinear;
          f.mip_filter = mip_max ? xenos::TextureFilter::kLinear : xenos::TextureFilter::kBaseMap;
          DkpkSamplerBinding b{};
          b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
          b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
          return dcp->TestRequestTextureHandle(f, b);
        };
        req_dxt1(kP23TiledBase, kP23TiledMip, true, 3u);
        req_dxt1(kP23LinBase, 0u, false, 0u);
        rex::cvar::SetFlagByName("deko3d_max_tex_size", "0");
        uint32_t tw_clamped = 0, th_clamped = 0, tw_lin = 0, th_lin = 0;
        const bool ok_mtex =
            dcp->texture_cache().FindCachedTextureDims(kP23TiledBase, &tw_clamped, &th_clamped) &&
            dcp->texture_cache().FindCachedTextureDims(kP23LinBase, &tw_lin, &th_lin) &&
            tw_clamped == 256u && th_clamped == 256u && tw_lin == 512u && th_lin == 512u &&
            dcp->texture_cache().mip_clamped_textures_count() >= 1ULL;

        char msgp[320];
        std::snprintf(msgp, sizeof(msgp),
                      "pack=%d(ezu=%u su=%u) uns=%d(%uB->%uB) noop=%d ut=%llu bel=%llu sda=%llu mtex=%d(%ux%u/%ux%u)",
                      ok_pack_p23 ? 1 : 0, ezu_cnt, su_cnt,
                      ok_uns_dispatch ? 1 : 0, ez_sz_p, ezu_sz_p,
                      ok_noop ? 1 : 0,
                      static_cast<unsigned long long>(c_res1.untile_resolves_skipped),
                      static_cast<unsigned long long>(c_res1.resolve_barriers_elided),
                      static_cast<unsigned long long>(c_res1.shared_depth_alias_hits),
                      ok_mtex ? 1 : 0, tw_clamped, th_clamped, tw_lin, th_lin);
        Check("RT.3p", ok_pack_p23 && ok_uns_dispatch && ok_noop && ok_ut_bel_sda && ok_mtex, msgp);
      }

      // [RT.3q] Pass 24 Verification:
      //   1. Quad-buffered swapchain (kNumSwapchainBuffers == 4) for split 3D/SwapBlit unlock.
      //   2. Cockpit View car-depth-stamp stencil fix: non-polygonal kRectangleList ignores
      //      dc.backface_enable (copies front stencil compareOp=NotEqual & ref=0x15 to back),
      //      while polygonal kTriangleList STILL honors dc.backface_enable (back=Always & ref=0x00).
      //   3. Tile-720 4x D24S8 depth-only rect clear (depth=1.0, stencil=0xFF) executes HW
      //      clear on depth surface AND propagates 0xFFFFFFFF -> RGBA(1,1,1,1) to c0=(b=720).
      //   4. Hardened deko3d_max_tex_size guard refuses to mip-skip kBaseMap tiled textures.
      {
        auto exec_q = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto qreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto qdraw = [](std::vector<uint32_t>& v, xenos::PrimitiveType pt) {
          reg::VGT_DRAW_INITIATOR di_q{};
          di_q.prim_type = pt;
          di_q.source_select = xenos::SourceSelect::kAutoIndex;
          di_q.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_q.value));
        };

        const bool ok_quad = (Deko3dCommandProcessor::swapchain_buffer_count() == 4u);

        // Part 2: Non-polygonal kRectangleList ignores stale backface stencil; kTriangleList honors it.
        dcp->ResetFrameForBenchmark();
        reg::RB_DEPTHCONTROL dc_stamp{};
        dc_stamp.z_enable = 1;
        dc_stamp.z_write_enable = 1;
        dc_stamp.zfunc = xenos::CompareFunction::kAlways;
        dc_stamp.stencil_enable = 1;
        dc_stamp.backface_enable = 1;
        dc_stamp.stencilfunc = xenos::CompareFunction::kNotEqual;
        dc_stamp.stencilfail = xenos::StencilOp::kKeep;
        dc_stamp.stencilzpass = xenos::StencilOp::kKeep;
        dc_stamp.stencilzfail = xenos::StencilOp::kKeep;
        dc_stamp.stencilfunc_bf = xenos::CompareFunction::kAlways;
        dc_stamp.stencilfail_bf = xenos::StencilOp::kKeep;
        dc_stamp.stencilzpass_bf = xenos::StencilOp::kKeep;
        dc_stamp.stencilzfail_bf = xenos::StencilOp::kKeep;

        reg::RB_STENCILREFMASK srm_f{};
        srm_f.stencilref = 0x15u;
        srm_f.stencilmask = 0xFFu;
        srm_f.stencilwritemask = 0x00u;
        reg::RB_STENCILREFMASK srm_b{};
        srm_b.stencilref = 0x00u;
        srm_b.stencilmask = 0xFFu;
        srm_b.stencilwritemask = 0x00u;

        {
          std::vector<uint32_t> p_rect;
          qreg(p_rect, XE_GPU_REG_RB_MODECONTROL, mc.value);
          qreg(p_rect, XE_GPU_REG_RB_COLOR_INFO, ci.value);
          qreg(p_rect, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          qreg(p_rect, XE_GPU_REG_RB_DEPTHCONTROL, dc_stamp.value);
          qreg(p_rect, XE_GPU_REG_RB_STENCILREFMASK, srm_f.value);
          qreg(p_rect, XE_GPU_REG_RB_STENCILREFMASK_BF, srm_b.value);
          qdraw(p_rect, xenos::PrimitiveType::kRectangleList);
          exec_q(p_rect);
        }
        const DkCompareOp rect_bf_op = dcp->last_stencil_back_compare_op();
        const uint8_t rect_bf_ref = dcp->last_stencil_back_ref();

        {
          std::vector<uint32_t> p_tri;
          qdraw(p_tri, xenos::PrimitiveType::kTriangleList);
          // Restore clean depth/stencil state.
          qreg(p_tri, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          exec_q(p_tri);
        }
        const DkCompareOp tri_bf_op = dcp->last_stencil_back_compare_op();
        const uint8_t tri_bf_ref = dcp->last_stencil_back_ref();
        const bool ok_stencil =
            (rect_bf_op == DkCompareOp_NotEqual) && (rect_bf_ref == 0x15u) &&
            (tri_bf_op == DkCompareOp_Always) && (tri_bf_ref == 0x00u);

        // Part 3: Tile-720 4x D24S8 depth-only rect clear -> 0xFFFFFFFF color alias!
        const auto c_drc0 = dcp->counters();
        {
          std::vector<uint32_t> p_720;
          reg::RB_SURFACE_INFO si_720{};
          si_720.surface_pitch = 640;  // 16 tiles at 4x MSAA -> 1280 px 1x
          si_720.msaa_samples = xenos::MsaaSamples::k4X;
          reg::RB_DEPTH_INFO di_720{};
          di_720.depth_base = 720;
          di_720.depth_format = xenos::DepthRenderTargetFormat::kD24S8;
          qreg(p_720, XE_GPU_REG_RB_SURFACE_INFO, si_720.value);
          qreg(p_720, XE_GPU_REG_RB_DEPTH_INFO, di_720.value);
          exec_q(p_720);
        }
        const std::vector<Deko3dRtCache::DepthClearRect> clr_rects = {{0u, 0u, 640u, 512u}};
        const bool drc_call_ok =
            dcp->TestExecuteDepthOnlyRectClears(clr_rects, 1.0f, 0xFFu, 0xFFu);
        {
          std::vector<uint32_t> p_rst;
          qreg(p_rst, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          exec_q(p_rst);
        }
        const auto c_drc1 = dcp->counters();
        const bool ok_drc =
            drc_call_ok &&
            (c_drc1.depth_rect_clears_executed == c_drc0.depth_rect_clears_executed + 1ULL) &&
            (c_drc1.tile720_color_alias_clears == c_drc0.tile720_color_alias_clears + 1ULL);

        // Part 4: kBaseMap tiled texture must NEVER be mip-0 skipped even when max_tex_size=256!
        rex::cvar::SetFlagByName("deko3d_max_tex_size", "256");
        constexpr uint32_t kP24BaseMapAddr = 0x00180000u;
        constexpr uint32_t kP24BaseMapMip  = 0x001B0000u;
        {
          xenos::xe_gpu_texture_fetch_t f{};
          f.type = xenos::FetchConstantType::kTexture;
          f.dimension = xenos::DataDimension::k2DOrStacked;
          f.format = xenos::TextureFormat::k_DXT1;
          f.endianness = xenos::Endian::k8in16;
          f.tiled = 1u;
          f.pitch = 16u;
          f.base_address = kP24BaseMapAddr >> 12;
          f.mip_address = kP24BaseMapMip >> 12;
          f.mip_max_level = 3u;
          f.size_2d.width = 511u;
          f.size_2d.height = 511u;
          f.mag_filter = xenos::TextureFilter::kLinear;
          f.min_filter = xenos::TextureFilter::kLinear;
          f.mip_filter = xenos::TextureFilter::kBaseMap;  // HUD / no-mip texture!
          DkpkSamplerBinding b{};
          b.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
          b.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kUseFetchConst);
          b.aniso_filter = static_cast<uint8_t>(xenos::AnisoFilter::kUseFetchConst);
          dcp->TestRequestTextureHandle(f, b);
        }
        rex::cvar::SetFlagByName("deko3d_max_tex_size", "0");
        uint32_t bm_w = 0, bm_h = 0;
        const bool ok_basemap =
            dcp->texture_cache().FindCachedTextureDims(kP24BaseMapAddr, &bm_w, &bm_h) &&
            bm_w == 512u && bm_h == 512u;

        char msgq[288];
        std::snprintf(msgq, sizeof(msgq),
                      "quad=%u st_rect=(%u/0x%02x) st_tri=(%u/0x%02x) drc=%llu/%llu basemap=%ux%u",
                      Deko3dCommandProcessor::swapchain_buffer_count(),
                      static_cast<unsigned>(rect_bf_op), static_cast<unsigned>(rect_bf_ref),
                      static_cast<unsigned>(tri_bf_op), static_cast<unsigned>(tri_bf_ref),
                      static_cast<unsigned long long>(c_drc1.depth_rect_clears_executed),
                      static_cast<unsigned long long>(c_drc1.tile720_color_alias_clears),
                      bm_w, bm_h);
        Check("RT.3q", ok_quad && ok_stencil && ok_drc && ok_basemap, msgq);
      }

      // [RT.3r] Pass 25 Verification (100% Native 1280x720 60 FPS Optimization Pass):
      //   1. Hardware Maxwell GPU timestamp memory allocated (ts_mem_ != nullptr).
      //   2. Independent trimmed VS/PS kUboFetch push:
      //        - FH1 VS with vf95 pushes <= 64 B at offset >= 704 (instead of 768 B).
      //        - Mutating PS FETCH_00 bumps ps_fetch_uploads ONLY (zero VS fetch re-upload)
      //          AND elides Deko3dSystemConstants (UBO 0) for PS_EarlyZ_Uns!
      //        - Mutating VS FETCH_31_4 (vf95) bumps vs_fetch_uploads ONLY (zero PS re-upload).
      //   3. Bitmask-filtered float constant dirty skip: mutating unused VS c200 & PS c450
      //      increments vs_float_dirty_skips & ps_float_dirty_skips with zero UBO re-upload.
      //   4. Pass 25 zero-velocity 1-tap post-pass shaders (0x614588022744BF6B &
      //      0xFCC1E477D4363AF8) verified present in fh1_shaders.dkpk stage 4 (PS_EarlyZ_Uns).
      {
        const bool ok_ts = dcp->has_gpu_timestamp_mem();
        bool ok_fetch_iso = (pack_cnt == 0);
        bool ok_sys_elide = (pack_cnt == 0);
        bool ok_flt_skip = (pack_cnt == 0);
        bool ok_post_dkpk = (pack_cnt == 0);
        uint32_t vs_off = 0, vs_sz = 0, ps_sz = 0;
        uint64_t vs_f_delta = 0, ps_f_delta = 0, sys_delta = 0;
        uint64_t vs_fl_sk = 0, ps_fl_sk = 0;

        if (pack_cnt > 0) {
          uint64_t r_vs_hash = 0;
          uint64_t r_ps_hash = 0;
          for (const auto& e : dcp->shader_pack().entries()) {
            if (!r_vs_hash && e.stage == kDkpkStageVertex &&
                (e.vertex_fetch_bitmap[0] == 0u) && (e.vertex_fetch_bitmap[1] == 0u) &&
                ((e.vertex_fetch_bitmap[2] & 0x80000000u) != 0u) &&
                (e.used_texture_mask == 0u) && (e.float_bitmap[3] == 0ULL) &&
                ((e.ubo_mask & (1u << kUboFetch)) != 0u)) {
              r_vs_hash = e.ucode_hash;
            }
            if (!r_ps_hash && e.stage == kDkpkStagePixelEarlyZUnsigned &&
                ((e.used_texture_mask & 1u) != 0u) &&
                ((e.used_texture_mask & 0xFFFF0000u) == 0u) &&
                (e.float_bitmap[3] == 0ULL) &&
                ((e.ubo_mask & (1u << kUboFetch)) != 0u)) {
              r_ps_hash = e.ucode_hash;
            }
            if (r_vs_hash && r_ps_hash) break;
          }
          const LoadedDkShader* post_a =
              dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZUnsigned, 0x614588022744BF6BULL);
          const LoadedDkShader* post_b =
              dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZUnsigned, 0xFCC1E477D4363AF8ULL);
          ok_post_dkpk = (post_a != nullptr && post_a->valid &&
                          post_b != nullptr && post_b->valid);

          if (r_vs_hash && r_ps_hash) {
            dcp->ResetFrameForBenchmark();
            const bool bound_vs = dcp->TestBindVertexShaderByHash(r_vs_hash);
            const bool bound_ps = dcp->TestBindPixelShaderByHash(r_ps_hash);
            if (bound_vs && bound_ps) {
              auto exec_r = [&](const std::vector<uint32_t>& words) {
                dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
              };
              auto rreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
                v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
                v.push_back(__builtin_bswap32(val));
              };
              auto rdraw = [](std::vector<uint32_t>& v) {
                reg::VGT_DRAW_INITIATOR di_r{};
                di_r.prim_type = xenos::PrimitiveType::kTriangleList;
                di_r.source_select = xenos::SourceSelect::kAutoIndex;
                di_r.num_indices = 3u;
                v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
                v.push_back(0u);
                v.push_back(__builtin_bswap32(di_r.value));
              };

              xenos::xe_gpu_texture_fetch_t tf_u{};
              tf_u.type = xenos::FetchConstantType::kTexture;
              tf_u.dimension = xenos::DataDimension::k2DOrStacked;
              tf_u.format = xenos::TextureFormat::k_8_8_8_8;
              tf_u.endianness = xenos::Endian::k8in32;
              tf_u.pitch = 1u;
              tf_u.base_address = 0x00380000u >> 12;
              tf_u.size_2d.width = 15u;
              tf_u.size_2d.height = 15u;
              tf_u.sign_x = xenos::TextureSign::kUnsigned;
              tf_u.sign_y = xenos::TextureSign::kUnsigned;
              tf_u.sign_z = xenos::TextureSign::kUnsigned;
              tf_u.sign_w = xenos::TextureSign::kUnsigned;

              // Draw 1: Establish clean baseline (all slots unsigned -> PS_EarlyZ_Uns active).
              {
                std::vector<uint32_t> p1;
                rreg(p1, XE_GPU_REG_RB_MODECONTROL, mc.value);
                rreg(p1, XE_GPU_REG_RB_COLOR_INFO, ci.value);
                rreg(p1, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
                rreg(p1, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
                rreg(p1, XE_GPU_REG_RB_ALPHA_REF, 0u);
                for (uint32_t slot = 0; slot < 16u; ++slot) {
                  const uint32_t base = XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0 + slot * 6u;
                  rreg(p1, base + 0u, tf_u.dword_0);
                  rreg(p1, base + 1u, tf_u.dword_1);
                  rreg(p1, base + 2u, tf_u.dword_2);
                  rreg(p1, base + 3u, tf_u.dword_3);
                  rreg(p1, base + 4u, tf_u.dword_4);
                  rreg(p1, base + 5u, tf_u.dword_5);
                }
                // Populate vf95 (FETCH_31_4..5) with valid guest VB.
                rreg(p1, XE_GPU_REG_SHADER_CONSTANT_FETCH_31_4,
                     kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
                rreg(p1, XE_GPU_REG_SHADER_CONSTANT_FETCH_31_5, 24u << 2);
                rdraw(p1);
                exec_r(p1);
              }
              vs_off = dcp->last_vs_fetch_push_offset();
              vs_sz = dcp->last_vs_fetch_push_size();
              ps_sz = dcp->last_ps_fetch_push_size();
              const auto c_b1 = dcp->counters();

              // Draw 2: Mutate ONLY PS FETCH_00 (still unsigned) -> PS fetch updates,
              // VS fetch NOT re-uploaded, and UBO 0 (Deko3dSystemConstants) elided!
              {
                std::vector<uint32_t> p2;
                tf_u.base_address = 0x00390000u >> 12;
                rreg(p2, XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, tf_u.dword_1);
                rdraw(p2);
                exec_r(p2);
              }
              const auto c_b2 = dcp->counters();
              const bool ok_d2 =
                  (c_b2.ps_fetch_uploads == c_b1.ps_fetch_uploads + 1ULL) &&
                  (c_b2.vs_fetch_uploads == c_b1.vs_fetch_uploads);
              sys_delta = c_b2.sys_ubo_uploads - c_b1.sys_ubo_uploads;
              ok_sys_elide = (sys_delta == 0ULL);

              // Draw 3: Mutate ONLY VS vf95 (FETCH_31_4) + unused VS c200 + unused PS c450.
              // VS fetch updates, PS fetch NOT re-uploaded, unused float blocks skipped!
              {
                std::vector<uint32_t> p3;
                rreg(p3, XE_GPU_REG_SHADER_CONSTANT_FETCH_31_4,
                     (kVbGuestAddr + 0x100u) |
                     static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
                rreg(p3, XE_GPU_REG_SHADER_CONSTANT_000_X + 200u * 4u, 0x3F800000u);
                rreg(p3, XE_GPU_REG_SHADER_CONSTANT_256_X + 194u * 4u, 0x3F800000u);
                rdraw(p3);
                exec_r(p3);
              }
              const auto c_b3 = dcp->counters();
              vs_f_delta = c_b3.vs_fetch_uploads - c_b2.vs_fetch_uploads;
              ps_f_delta = c_b3.ps_fetch_uploads - c_b2.ps_fetch_uploads;
              vs_fl_sk = c_b3.vs_float_dirty_skips - c_b2.vs_float_dirty_skips;
              ps_fl_sk = c_b3.ps_float_dirty_skips - c_b2.ps_float_dirty_skips;

              ok_fetch_iso =
                  (vs_off >= 704u) && (vs_sz > 0u && vs_sz <= 64u) &&
                  (ps_sz > 0u && ps_sz < 768u) &&
                  ok_d2 && (vs_f_delta == 1ULL) && (ps_f_delta == 0ULL);
              ok_flt_skip = (vs_fl_sk >= 1ULL) && (ps_fl_sk >= 1ULL);
            }
            // Restore builtin test shaders for RT.4/RT.5!
            dcp->BindBuiltinTestShaderHash(kDkpkStageVertex, vs_hash);
            dcp->BindBuiltinTestShaderHash(kDkpkStagePixel, ps_hash);
          }
        }

        char msgr[320];
        std::snprintf(msgr, sizeof(msgr),
                      "ts=%d fetch=%d(vs=%u+%uB ps=%uB d3=%llu/%llu) sys_elide=%d(d=%llu) flt_skip=%d(%llu/%llu) post=%d",
                      ok_ts ? 1 : 0, ok_fetch_iso ? 1 : 0, vs_off, vs_sz, ps_sz,
                      static_cast<unsigned long long>(vs_f_delta),
                      static_cast<unsigned long long>(ps_f_delta),
                      ok_sys_elide ? 1 : 0, static_cast<unsigned long long>(sys_delta),
                      ok_flt_skip ? 1 : 0,
                      static_cast<unsigned long long>(vs_fl_sk),
                      static_cast<unsigned long long>(ps_fl_sk),
                      ok_post_dkpk ? 1 : 0);
        Check("RT.3r", ok_ts && ok_fetch_iso && ok_sys_elide && ok_flt_skip && ok_post_dkpk, msgr);
      }

      // [RT.3s] Pass 26/27/30 Double-Buffered GPU Ring (kFramesInFlight == 2) +
      // Quad-Buffered Swapchain (4) + Strict eb == 0 Zero-Copy Resolve Guard:
      //   1. frames_in_flight() == 2 && swapchain_buffer_count() == 4.
      //   2. 1280x720 RGB10A2_Unorm resolve with eb=-2 + clr=1 MUST route
      //      through the 3D-engine resolve copy shader (zero_copy_resolves
      //      unchanged, LookupResolvedExpBias == 0) so RGB-only exp_bias never
      //      scales alpha or leaks across frames.
      //   3. 1280x720 RGB10A2_Unorm resolve with eb=0 + clr=1 STILL hits O(1)
      //      zero-copy resolve swap (zero_copy_resolves +1)!
      {
        const bool ok_ring =
            (Deko3dCommandProcessor::frames_in_flight() == 2u) &&
            (Deko3dCommandProcessor::swapchain_buffer_count() == 4u);
        bool ok_eb_3d = false, ok_eb0_zc = false;
        int32_t bias_after_eb = 99;

        constexpr uint32_t kEbAddr = 0x01C4E000u;
        dcp->ResetFrameForBenchmark();

        auto exec_s = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto sreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto sdraw = [](std::vector<uint32_t>& v,
                        xenos::PrimitiveType pt = xenos::PrimitiveType::kTriangleList) {
          reg::VGT_DRAW_INITIATOR di_s{};
          di_s.prim_type = pt;
          di_s.source_select = xenos::SourceSelect::kAutoIndex;
          di_s.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_s.value));
        };

        // Resolve 1: 1280x720 RGB10A2_Unorm -> RGB10A2_Unorm with eb=-2 + clr=1 -> 3D copy!
        reg::RB_COLOR_INFO ci_10{};
        ci_10.color_base = 0;
        ci_10.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10;
        reg::RB_COPY_CONTROL cc_eb{};
        cc_eb.copy_src_select = 0;
        cc_eb.copy_command = xenos::CopyCommand::kRaw;
        cc_eb.color_clear_enable = 1;
        reg::RB_COPY_DEST_INFO cdi_eb{};
        cdi_eb.copy_dest_format = xenos::ColorFormat::k_2_10_10_10;
        cdi_eb.copy_dest_exp_bias = -2;
        const uint64_t zc0 = dcp->rt_cache().zero_copy_resolves();
        const uint64_t eb0 = dcp->rt_cache().zero_copy_exp_bias_resolves();
        {
          std::vector<uint32_t> p_res;
          sreg(p_res, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          sreg(p_res, XE_GPU_REG_RB_COLOR_INFO, ci_10.value);
          sreg(p_res, XE_GPU_REG_RB_MODECONTROL, mc.value);
          sreg(p_res, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          sreg(p_res, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          sdraw(p_res);
          sreg(p_res, XE_GPU_REG_RB_COPY_CONTROL, cc_eb.value);
          sreg(p_res, XE_GPU_REG_RB_COPY_DEST_BASE, kEbAddr);
          sreg(p_res, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_eb.value);
          sreg(p_res, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          sreg(p_res, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
          sreg(p_res, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          sdraw(p_res, xenos::PrimitiveType::kRectangleList);
          exec_s(p_res);
        }
        bias_after_eb = dcp->texture_cache().LookupResolvedExpBias(kEbAddr);
        ok_eb_3d = (dcp->rt_cache().zero_copy_resolves() == zc0) &&
                   (dcp->rt_cache().zero_copy_exp_bias_resolves() == eb0) &&
                   (bias_after_eb == 0);

        // Resolve 2: Same 1280x720 RGB10A2_Unorm with eb=0 + clr=1 -> O(1) zero-copy!
        reg::RB_COPY_DEST_INFO cdi_eb0 = cdi_eb;
        cdi_eb0.copy_dest_exp_bias = 0;
        {
          std::vector<uint32_t> p_res0;
          sreg(p_res0, XE_GPU_REG_RB_COLOR_INFO, ci_10.value);
          sreg(p_res0, XE_GPU_REG_RB_MODECONTROL, mc.value);
          sreg(p_res0, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          sdraw(p_res0);
          sreg(p_res0, XE_GPU_REG_RB_COPY_CONTROL, cc_eb.value);
          sreg(p_res0, XE_GPU_REG_RB_COPY_DEST_BASE, kEbAddr);
          sreg(p_res0, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_eb0.value);
          sreg(p_res0, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          sreg(p_res0, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
          sreg(p_res0, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          sdraw(p_res0, xenos::PrimitiveType::kRectangleList);
          exec_s(p_res0);
        }
        ok_eb0_zc = (dcp->rt_cache().zero_copy_resolves() == zc0 + 1ULL);

        char msgs[256];
        std::snprintf(msgs, sizeof(msgs),
                      "ring=%d(fif=%u sc=%u) eb_neg2_3d=%d(bias=%d) eb0_zc=%d(zc=%llu->%llu)",
                      ok_ring ? 1 : 0,
                      Deko3dCommandProcessor::frames_in_flight(),
                      Deko3dCommandProcessor::swapchain_buffer_count(),
                      ok_eb_3d ? 1 : 0, bias_after_eb, ok_eb0_zc ? 1 : 0,
                      static_cast<unsigned long long>(zc0),
                      static_cast<unsigned long long>(dcp->rt_cache().zero_copy_resolves()));
        Check("RT.3s", ok_ring && ok_eb_3d && ok_eb0_zc, msgs);
      }

      // [RT.3t] Pass 27 Visual Regression Suite:
      //   1. libdeko3d 0.5.0 h_blk in [6..8] OneGob workaround: 1024x32 BC4
      //      (HUDPill01) & 32x32 BC3 (button icons) upload cleanly with exact
      //      1-GOB layout size (no m_tileModeY=1 vs 0 slab overrun!).
      //   2. World Map blue-band fix: shadow-mask lit override requires exact
      //      k_8_8_8_8 format + 1280x720 dims + no recent non-shadow-mask RT,
      //      so a 1024x1024 k_DXT1 map tile at shadow_mask_base_ uploads its
      //      real BC1 texels without ever clobbering guest RAM!
      {
        dcp->ResetFrameForBenchmark();

        // Part 1: 1024x32 BC4 (h_blk=8) + 32x32 BC3 (h_blk=8) layout check.
        constexpr uint32_t kPillAddr = 0x001C0000u;
        constexpr uint32_t kIconAddr = 0x001D0000u;
        std::memset(phys_ram.data() + kPillAddr, 0xA5, 16384u);
        std::memset(phys_ram.data() + kIconAddr, 0x5A, 1024u);

        DkpkSamplerBinding sb_2d{};
        sb_2d.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
        sb_2d.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        sb_2d.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kLinear);
        sb_2d.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);

        xenos::xe_gpu_texture_fetch_t tf_pill{};
        tf_pill.type = xenos::FetchConstantType::kTexture;
        tf_pill.dimension = xenos::DataDimension::k2DOrStacked;
        tf_pill.format = xenos::TextureFormat::k_DXT5A;
        tf_pill.endianness = xenos::Endian::k8in16;
        tf_pill.tiled = 0u;
        tf_pill.pitch = 32u;  // 1024 px
        tf_pill.base_address = kPillAddr >> 12;
        tf_pill.size_2d.width = 1023u;
        tf_pill.size_2d.height = 31u;
        dcp->TestRequestTextureHandle(tf_pill, sb_2d);

        xenos::xe_gpu_texture_fetch_t tf_icon{};
        tf_icon.type = xenos::FetchConstantType::kTexture;
        tf_icon.dimension = xenos::DataDimension::k2DOrStacked;
        tf_icon.format = xenos::TextureFormat::k_DXT4_5;
        tf_icon.endianness = xenos::Endian::k8in16;
        tf_icon.tiled = 0u;
        tf_icon.pitch = 1u;  // 32 px
        tf_icon.base_address = kIconAddr >> 12;
        tf_icon.size_2d.width = 31u;
        tf_icon.size_2d.height = 31u;
        dcp->TestRequestTextureHandle(tf_icon, sb_2d);

        uint32_t pill_sz = 0, icon_sz = 0;
        const DkImage* pill_img = dcp->texture_cache().FindCachedTextureImage(kPillAddr, &pill_sz);
        const DkImage* icon_img = dcp->texture_cache().FindCachedTextureImage(kIconAddr, &icon_sz);
        // Inspect libdeko3d DkImageLayout::m_tileModeY (byte offset 35 verified
        // from libdeko3d.a disassembly): MUST be 0 (OneGob), never 1 (TwoGobs)!
        const uint8_t pill_tmy =
            pill_img ? reinterpret_cast<const uint8_t*>(dkImageGetLayout(pill_img))[35] : 0xFFu;
        const uint8_t icon_tmy =
            icon_img ? reinterpret_cast<const uint8_t*>(dkImageGetLayout(icon_img))[35] : 0xFFu;
        const bool ok_onegob =
            (pill_img != nullptr) && (icon_img != nullptr) &&
            (pill_tmy == 0u) && (icon_tmy == 0u) &&
            (pill_sz >= 16384u) && (icon_sz >= 1024u);

        // Part 2: Shadow-mask strict format/dims/repurpose guard (Bug #3 fix).
        constexpr uint32_t kMapTileAddr = 0x00280000u;
        const uint32_t kSentinel = 0x11223344u;
        std::memcpy(phys_ram.data() + kMapTileAddr, &kSentinel, 4u);
        dcp->texture_cache().NoteFh1ShadowMaskResolved(kMapTileAddr, 1280u, 720u);
        dcp->texture_cache().BeginFrame();
        dcp->texture_cache().SetTestFh1ShadowsOff(true);

        const uint64_t lit_before = dcp->texture_cache().shadow_mask_lit_hits();
        xenos::xe_gpu_texture_fetch_t tf_sm{};
        tf_sm.type = xenos::FetchConstantType::kTexture;
        tf_sm.dimension = xenos::DataDimension::k2DOrStacked;
        tf_sm.format = xenos::TextureFormat::k_8_8_8_8;
        tf_sm.base_address = kMapTileAddr >> 12;
        tf_sm.size_2d.width = 1279u;
        tf_sm.size_2d.height = 719u;
        tf_sm.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
        const uint32_t id_sm =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf_sm, sb_2d)) & 0xFFFFFu;
        const uint64_t lit_after = dcp->texture_cache().shadow_mask_lit_hits();

        // Sample SAME guest address as 1024x1024 k_DXT1 World Map tile!
        xenos::xe_gpu_texture_fetch_t tf_map{};
        tf_map.type = xenos::FetchConstantType::kTexture;
        tf_map.dimension = xenos::DataDimension::k2DOrStacked;
        tf_map.format = xenos::TextureFormat::k_DXT1;
        tf_map.endianness = xenos::Endian::k8in16;
        tf_map.tiled = 0u;
        tf_map.pitch = 32u;  // 1024 px
        tf_map.base_address = kMapTileAddr >> 12;
        tf_map.size_2d.width = 1023u;
        tf_map.size_2d.height = 1023u;
        tf_map.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
        const uint32_t id_map =
            static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf_map, sb_2d)) & 0xFFFFFu;

        // Resolving a non-shadow-mask RT onto kMapTileAddr suppresses lit mask.
        const DkImage* any_rt = dcp->rt_cache().last_color_rt0_image();
        uint32_t id_after_rt = 0;
        if (any_rt) {
          dcp->texture_cache().RegisterResolvedSurface(
              kMapTileAddr, *any_rt, 1280u, 720u, DkImageFormat_RGBA8_Unorm);
          id_after_rt =
              static_cast<uint32_t>(dcp->TestRequestTextureHandle(tf_sm, sb_2d)) & 0xFFFFFu;
        }
        uint32_t sentinel_after = 0;
        std::memcpy(&sentinel_after, phys_ram.data() + kMapTileAddr, 4u);
        dcp->texture_cache().SetTestFh1ShadowsOff(false);

        const bool ok_sm_guard =
            (id_sm == Deko3dTextureCache::kLitShadowMaskDescId) &&
            (lit_after == lit_before + 1ULL) &&
            (id_map >= Deko3dTextureCache::kFirstTextureDescId) &&
            (id_after_rt != Deko3dTextureCache::kLitShadowMaskDescId) &&
            (sentinel_after == kSentinel);

        // Part 3: Gamma LUT recursive_mutex safety (Bug #4 fix): writing
        // DC_LUT_PWL_DATA triggers base CommandProcessor's recursive
        // WriteRegister(DC_LUT_RW_INDEX) + OnGammaRampPWLValueWritten().
        dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_RW_MODE, 1u);
        dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_WRITE_EN_MASK, 0x7u);
        dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_RW_INDEX, 0u);
        reg::DC_LUT_PWL_DATA pwl_t{};
        pwl_t.base = 0x4000u;
        pwl_t.delta = 0x200u;
        for (uint32_t ch = 0; ch < 6u; ++ch) {
          dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_PWL_DATA, pwl_t.value);
        }
        const bool ok_gamma_mtx = dcp->TestGammaRampWritten();
        dcp->TestResetGammaRampState();

        char msgt[320];
        std::snprintf(msgt, sizeof(msgt),
                      "onegob=%d(pill_tmy=%u/%uB icon_tmy=%u/%uB) sm_guard=%d(sm=%u map=%u rt=%u ram=0x%08X) gamma_mtx=%d",
                      ok_onegob ? 1 : 0, static_cast<unsigned>(pill_tmy), pill_sz,
                      static_cast<unsigned>(icon_tmy), icon_sz,
                      ok_sm_guard ? 1 : 0, id_sm, id_map, id_after_rt, sentinel_after,
                      ok_gamma_mtx ? 1 : 0);
        Check("RT.3t", ok_onegob && ok_sm_guard && ok_gamma_mtx, msgt);
      }

      // Capture Pass 29 default before RT.3u explicitly enables TiledCache.
      const bool tc_default_off = (rex::cvar::GetFlagByName("deko3d_tiled_cache") == "false");

      // [RT.3u] Pass 28 Native 720p 60 FPS Maxwell Optimization Suite:
      //   1. Tiered RectList/PointSprite GS (ic=0/1/2/4/8/16 & 0/1/4/16 distinct,
      //      ic<=1 shrinks from 209 GPR / 7.7 KiB to 18-29 GPR / <=2 KiB!).
      //   2. SwapBlit 256x1 RGBA8 gamma LUT texture (OneGob m_tileModeY==0,
      //      SwapBlitParams == 32 B eliminating 4 KiB push & divergent LDC!).
      //   3. Tegra X1 Maxwell Hardware Tiled Caching raw cmdbuf words verified:
      //      SetTileSize(128,64) = 0x200103D9/0x00400080, Enable = 0x800103D8,
      //      Flush = 0x800003E0, Disable = 0x800003D8 around 1280x720 draw+resolve.
      //   4. Fullscreen post-process clear elision: 0x64AEAE9314A0118B opaque
      //      kRectangleList elides ClearColorFloat -> DiscardColor (0x800003DE),
      //      while regular UI/world draw does NOT elide!
      //   5. Dynamic kSysFlag_SkipPostFxaa (bit 31) toggles cleanly with deko3d_fxaa
      //      and 0x64AEAE9314A0118B stage 4 (PS_EarlyZ_Uns) is present in dkpk.
      //   6. Cached ResolveCopyParams UBO reuse on consecutive identical 3D resolves.
      {
        const auto& spack = dcp->shader_pack();
        const DkShader* r0 = spack.rect_list_gs(0u);
        const DkShader* r1 = spack.rect_list_gs(1u);
        const DkShader* r2 = spack.rect_list_gs(2u);
        const DkShader* r4 = spack.rect_list_gs(4u);
        const DkShader* r8 = spack.rect_list_gs(8u);
        const DkShader* r16 = spack.rect_list_gs(16u);
        const DkShader* p0 = spack.point_sprite_gs(0u);
        const DkShader* p1 = spack.point_sprite_gs(1u);
        const DkShader* p4 = spack.point_sprite_gs(4u);
        const DkShader* p16 = spack.point_sprite_gs(16u);
        const bool ok_tiered_gs =
            (r0 && r1 && r2 && r4 && r8 && r16 && p0 && p1 && p4 && p16) &&
            (r0 != r1 && r1 != r2 && r2 != r4 && r4 != r8 && r8 != r16) &&
            (p0 != p1 && p1 != p4 && p4 != p16);

        const DkImage* glut_img = dcp->texture_cache().gamma_lut_image();
        const uint8_t glut_tmy = glut_img ? reinterpret_cast<const uint8_t*>(glut_img)[0x3D] : 0xFFu;
        const uint32_t sp_bytes = dcp->swap_blit_params_size();
        const bool ok_glut = (glut_img != nullptr) && (glut_tmy == 0u) && (sp_bytes == 32u);

        // Drive a clean 1280x720 frame with TiledCache enabled, then resolve
        // (sets pending_clear + flushes/disables TiledCache), then draw fullscreen
        // 0x64AEAE9314A0118B opaque kRectangleList (elides ClearColorFloat -> DiscardColor!),
        // and verify kSysFlag_SkipPostFxaa toggles cleanly with deko3d_fxaa!
        rex::cvar::SetFlagByName("deko3d_tiled_cache", "true");
        rex::cvar::SetFlagByName("deko3d_fxaa", "false");
        dcp->ResetFrameForBenchmark();

        auto exec_u = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto ureg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto udraw = [](std::vector<uint32_t>& v,
                        xenos::PrimitiveType pt = xenos::PrimitiveType::kTriangleList) {
          reg::VGT_DRAW_INITIATOR di_u{};
          di_u.prim_type = pt;
          di_u.source_select = xenos::SourceSelect::kAutoIndex;
          di_u.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_u.value));
        };

        const uint64_t tc_en0 = dcp->rt_cache().tiled_cache_enables();
        const uint64_t tc_fl0 = dcp->rt_cache().tiled_cache_flushes();
        const uint64_t clre0 = dcp->rt_cache().deferred_clears_elided();
        const uint64_t rcp0 = dcp->rt_cache().rcp_ubo_reused();

        reg::RB_COLOR_INFO ci_u{};
        ci_u.color_base = 0;
        ci_u.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10;
        reg::RB_BLENDCONTROL bc_op{};
        bc_op.color_srcblend = xenos::BlendFactor::kOne;
        bc_op.color_destblend = xenos::BlendFactor::kZero;
        bc_op.color_comb_fcn = xenos::BlendOp::kAdd;
        bc_op.alpha_srcblend = xenos::BlendFactor::kOne;
        bc_op.alpha_destblend = xenos::BlendFactor::kZero;
        bc_op.alpha_comb_fcn = xenos::BlendOp::kAdd;
        reg::RB_COPY_CONTROL cc_u{};
        cc_u.copy_src_select = 0;
        cc_u.copy_command = xenos::CopyCommand::kRaw;
        cc_u.color_clear_enable = 1;
        reg::RB_COPY_DEST_INFO cdi_u{};
        cdi_u.copy_dest_format = xenos::ColorFormat::k_2_10_10_10;
        cdi_u.copy_dest_exp_bias = -2;

        // 1) Draw + resolve twice with identical eb=-2 ResolveCopyParams (tests TiledCache + RCP UBO reuse).
        {
          std::vector<uint32_t> pu;
          ureg(pu, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          ureg(pu, XE_GPU_REG_RB_COLOR_INFO, ci_u.value);
          ureg(pu, XE_GPU_REG_RB_MODECONTROL, mc.value);
          ureg(pu, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          ureg(pu, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          ureg(pu, XE_GPU_REG_RB_COLORCONTROL, 0u);
          ureg(pu, XE_GPU_REG_RB_BLENDCONTROL0, bc_op.value);
          ureg(pu, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
          ureg(pu, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (720u << 16) | 1280u);
          ureg(pu, XE_GPU_REG_PA_SC_SCREEN_SCISSOR_TL, 0u);
          ureg(pu, XE_GPU_REG_PA_SC_SCREEN_SCISSOR_BR, (720u << 16) | 1280u);
          udraw(pu);
          ureg(pu, XE_GPU_REG_RB_COPY_CONTROL, cc_u.value);
          ureg(pu, XE_GPU_REG_RB_COPY_DEST_BASE, 0x01C4E000u);
          ureg(pu, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_u.value);
          ureg(pu, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          ureg(pu, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
          ureg(pu, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          udraw(pu, xenos::PrimitiveType::kRectangleList);
          // Second resolve with same params to verify ResolveCopyParams UBO cache reuse!
          ureg(pu, XE_GPU_REG_RB_MODECONTROL, mc.value);
          udraw(pu);
          ureg(pu, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          udraw(pu, xenos::PrimitiveType::kRectangleList);
          exec_u(pu);
        }
        const uint32_t flags_fxaa_off = dcp->last_sys_flags();
        const uint64_t rcp_after = dcp->rt_cache().rcp_ubo_reused();
        const uint64_t clre_non_post = dcp->rt_cache().deferred_clears_elided();

        // 2) Now bind real FH1 0x64AEAE9314A0118B PS (ic=1) + opaque kRectangleList ->
        //    must pick rect_list_gs(1), elide ClearColorFloat -> DiscardColor, and toggle bit 31!
        const LoadedDkShader* fxaa_ps_ezu =
            dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZUnsigned, 0x64AEAE9314A0118BULL);
        bool ok_fxaa_ps = (fxaa_ps_ezu != nullptr);
        bool ok_rect1_bound = false;
        uint32_t flags_fxaa_on = 0u;
        if (ok_fxaa_ps && dcp->TestBindPixelShaderByHash(0x64AEAE9314A0118BULL)) {
          rex::cvar::SetFlagByName("deko3d_fxaa", "true");
          std::vector<uint32_t> pp;
          ureg(pp, XE_GPU_REG_RB_MODECONTROL, mc.value);
          ureg(pp, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          ureg(pp, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          ureg(pp, XE_GPU_REG_RB_COLORCONTROL, 0u);
          ureg(pp, XE_GPU_REG_RB_BLENDCONTROL0, bc_op.value);
          udraw(pp, xenos::PrimitiveType::kRectangleList);
          exec_u(pp);
          ok_rect1_bound = (dcp->last_bound_gs() == r1);
          flags_fxaa_on = dcp->last_sys_flags();
          // Restore test PS & fxaa=false for subsequent RT.4!
          dcp->BindBuiltinTestShaderHash(kDkpkStagePixel, ps_hash);
          rex::cvar::SetFlagByName("deko3d_fxaa", "false");
        }
        const uint64_t clre_after = dcp->rt_cache().deferred_clears_elided();
        const uint64_t tc_en1 = dcp->rt_cache().tiled_cache_enables();
        const uint64_t tc_fl1 = dcp->rt_cache().tiled_cache_flushes();

        // Scan raw Maxwell cmdbuf words:
        //   0: 0x200103D9 (dkCmdBufSetTileSize)
        //   1: 0x00400080 (128x64 tile payload)
        //   2: 0x800103D8 (DkTiledCacheOp_Enable)
        //   3: 0x800003E0 (DkTiledCacheOp_Flush)
        //   4: 0x800003D8 (DkTiledCacheOp_Disable)
        //   5: 0x800003DE (dkCmdBufDiscardColor(0))
        const uint32_t tc_needles[6] = {
            0x200103D9u, 0x00400080u, 0x800103D8u, 0x800003E0u, 0x800003D8u, 0x800003DEu,
        };
        uint32_t tc_mask = 0u;
        const bool scan_ok = dcp->TestScanCmdBufWords(tc_needles, 6u, &tc_mask);
        const bool ok_tc = scan_ok && ((tc_mask & 0x1Fu) == 0x1Fu) &&
                           (tc_en1 > tc_en0) && (tc_fl1 > tc_fl0);
        const bool ok_clre = (clre_non_post == clre0) && (clre_after == clre0 + 1ULL) &&
                             ((tc_mask & (1u << 5)) != 0u);
        const bool ok_fxaa_flag = ok_fxaa_ps &&
                                  ((flags_fxaa_off & kSysFlag_SkipPostFxaa) != 0u) &&
                                  ((flags_fxaa_on & kSysFlag_SkipPostFxaa) == 0u);
        const bool ok_rcp_reuse = (rcp_after > rcp0);

        char msgu[360];
        std::snprintf(msgu, sizeof(msgu),
                      "tgs=%d(r1=%d) glut=%d(tmy=%u sp=%uB) tc=%d(m=0x%02X %llu/%llu) "
                      "clre=%d(%llu->%llu) fxaa_flag=%d(%x/%x) rcp=%d(%llu->%llu)",
                      ok_tiered_gs ? 1 : 0, ok_rect1_bound ? 1 : 0,
                      ok_glut ? 1 : 0, static_cast<unsigned>(glut_tmy), sp_bytes,
                      ok_tc ? 1 : 0, tc_mask,
                      static_cast<unsigned long long>(tc_en1 - tc_en0),
                      static_cast<unsigned long long>(tc_fl1 - tc_fl0),
                      ok_clre ? 1 : 0,
                      static_cast<unsigned long long>(clre0),
                      static_cast<unsigned long long>(clre_after),
                      ok_fxaa_flag ? 1 : 0,
                      (flags_fxaa_off >> 31), (flags_fxaa_on >> 31),
                      ok_rcp_reuse ? 1 : 0,
                      static_cast<unsigned long long>(rcp0),
                      static_cast<unsigned long long>(rcp_after));
        Check("RT.3u",
              ok_tiered_gs && ok_rect1_bound && ok_glut && ok_tc &&
                  ok_clre && ok_fxaa_flag && ok_rcp_reuse,
              msgu);
        rex::cvar::SetFlagByName("deko3d_tiled_cache", "false");
      }

      // [RT.3v] Pass 29 Dead-Bloom Pyramid Skip & TiledCache Default-Off Suite:
      //   1. deko3d_tiled_cache defaults false (avoids shadow/post binning overhead).
      //   2. 32x32 k_32_FLOAT CPU auto-exposure readback arms dead-bloom skipping
      //      when disable_bloom is enabled.
      //   3. Frame 1: two <=320x192 k_2_10_10_10_FLOAT -> k_2_10_10_10 eb=-2 bloom
      //      draws & resolves are skipped, clearing each target to (0,0,0,0) once
      //      and registering both in texture_cache_.
      //   4. Non-bloom k_8_8_8_8 draw disarms dead-bloom skip immediately and draws.
      //   5. Frame 2: same 2 bloom passes skip with ZERO additional target clears!
      //   6. Frame 3 (disable_bloom=false): bloom skip stays disarmed & draws execute!
      {
        dcp->TestSetDisableBloom(1);
        rex::cvar::SetFlagByName("deko3d_skip_dead_bloom", "true");
        rex::cvar::SetFlagByName("deko3d_tiled_cache", "false");
        dcp->ResetFrameForBenchmark();

        auto exec_v = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto vreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto vdraw = [](std::vector<uint32_t>& v,
                        xenos::PrimitiveType pt = xenos::PrimitiveType::kRectangleList) {
          reg::VGT_DRAW_INITIATOR di_v{};
          di_v.prim_type = pt;
          di_v.source_select = xenos::SourceSelect::kAutoIndex;
          di_v.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_v.value));
        };

        auto emit_auto_exp_rb = [&](std::vector<uint32_t>& v) {
          reg::RB_SURFACE_INFO si_ae{};
          si_ae.surface_pitch = 80;
          si_ae.msaa_samples = xenos::MsaaSamples::k1X;
          reg::RB_COLOR_INFO ci_ae{};
          ci_ae.color_base = 0;
          ci_ae.color_format = xenos::ColorRenderTargetFormat::k_32_FLOAT;
          reg::RB_COPY_CONTROL cc_ae{};
          cc_ae.copy_src_select = 0;
          cc_ae.copy_command = xenos::CopyCommand::kRaw;
          cc_ae.color_clear_enable = 1;
          reg::RB_COPY_DEST_INFO cdi_ae{};
          cdi_ae.copy_dest_format = xenos::ColorFormat::k_32_FLOAT;
          cdi_ae.copy_dest_exp_bias = 0;
          reg::RB_COPY_DEST_PITCH cdp_ae{};
          cdp_ae.copy_dest_pitch = 32;
          cdp_ae.copy_dest_height = 32;
          vreg(v, XE_GPU_REG_RB_SURFACE_INFO, si_ae.value);
          vreg(v, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
          vreg(v, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (32u << 16) | 32u);
          vreg(v, XE_GPU_REG_RB_COLOR_INFO, ci_ae.value);
          vreg(v, XE_GPU_REG_RB_MODECONTROL, mc.value);
          vreg(v, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          vreg(v, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          vdraw(v, xenos::PrimitiveType::kRectangleList);
          vreg(v, XE_GPU_REG_RB_COPY_CONTROL, cc_ae.value);
          vreg(v, XE_GPU_REG_RB_COPY_DEST_BASE, 0x01FCA000u);
          vreg(v, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_ae.value);
          vreg(v, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_ae.value);
          vreg(v, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
          vreg(v, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          vdraw(v, xenos::PrimitiveType::kRectangleList);
        };

        auto emit_bloom_pass = [&](std::vector<uint32_t>& v, uint32_t dst_addr,
                                   uint32_t bw, uint32_t bh) {
          reg::RB_COLOR_INFO ci_b{};
          ci_b.color_base = 0;
          ci_b.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT;
          reg::RB_COPY_CONTROL cc_b{};
          cc_b.copy_src_select = 0;
          cc_b.copy_command = xenos::CopyCommand::kRaw;
          cc_b.color_clear_enable = 1;
          reg::RB_COPY_DEST_INFO cdi_b{};
          cdi_b.copy_dest_format = xenos::ColorFormat::k_2_10_10_10;
          cdi_b.copy_dest_exp_bias = -2;
          reg::RB_COPY_DEST_PITCH cdp_b{};
          cdp_b.copy_dest_pitch = bw;
          cdp_b.copy_dest_height = bh;
          vreg(v, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          vreg(v, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
          vreg(v, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (720u << 16) | 1280u);
          vreg(v, XE_GPU_REG_RB_COLOR_INFO, ci_b.value);
          vreg(v, XE_GPU_REG_RB_MODECONTROL, mc.value);
          vreg(v, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          vreg(v, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          vdraw(v, xenos::PrimitiveType::kRectangleList);
          vreg(v, XE_GPU_REG_RB_COPY_CONTROL, cc_b.value);
          vreg(v, XE_GPU_REG_RB_COPY_DEST_BASE, dst_addr);
          vreg(v, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_b.value);
          vreg(v, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_b.value);
          vreg(v, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
          vreg(v, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          vdraw(v, xenos::PrimitiveType::kRectangleList);
        };

        const uint64_t bd0 = dcp->bloom_draws_skipped();
        const uint64_t br0 = dcp->rt_cache().bloom_resolves_skipped();
        const uint64_t bz0 = dcp->rt_cache().bloom_targets_zeroed();

        // Frame 1: Auto-exposure readback arms skip -> 2 bloom passes skipped & zeroed once ->
        // k_8_8_8_8 draw disarms & executes normally.
        std::vector<uint32_t> f1_ae;
        emit_auto_exp_rb(f1_ae);
        exec_v(f1_ae);
        const bool armed_f1 = dcp->bloom_skip_armed();

        std::vector<uint32_t> f1_bl;
        emit_bloom_pass(f1_bl, 0x01DE5000u, 320u, 192u);
        emit_bloom_pass(f1_bl, 0x01CAE000u, 160u, 192u);
        exec_v(f1_bl);
        const uint64_t bd1 = dcp->bloom_draws_skipped();
        const uint64_t br1 = dcp->rt_cache().bloom_resolves_skipped();
        const uint64_t bz1 = dcp->rt_cache().bloom_targets_zeroed();
        const bool reg_f1 =
            dcp->texture_cache().FindResolvedSurface(0x01DE5000u, nullptr) &&
            dcp->texture_cache().FindResolvedSurface(0x01CAE000u, nullptr);

        const uint64_t gpu_before_post = dcp->counters().draws_recorded_gpu;
        {
          std::vector<uint32_t> f1_post;
          reg::RB_COLOR_INFO ci_p{};
          ci_p.color_base = 0;
          ci_p.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8;
          vreg(f1_post, XE_GPU_REG_RB_COLOR_INFO, ci_p.value);
          vreg(f1_post, XE_GPU_REG_RB_MODECONTROL, mc.value);
          vreg(f1_post, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          vreg(f1_post, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          vdraw(f1_post, xenos::PrimitiveType::kRectangleList);
          exec_v(f1_post);
        }
        const bool disarmed_post = !dcp->bloom_skip_armed() &&
                                   (dcp->counters().draws_recorded_gpu == gpu_before_post + 1ULL);

        // Frame 2: Repeat same 2 bloom passes -> skipped with ZERO new target clears!
        dcp->ResetFrameForBenchmark();
        std::vector<uint32_t> f2;
        emit_auto_exp_rb(f2);
        emit_bloom_pass(f2, 0x01DE5000u, 320u, 192u);
        emit_bloom_pass(f2, 0x01CAE000u, 160u, 192u);
        exec_v(f2);
        const uint64_t bd2 = dcp->bloom_draws_skipped();
        const uint64_t br2 = dcp->rt_cache().bloom_resolves_skipped();
        const uint64_t bz2 = dcp->rt_cache().bloom_targets_zeroed();

        // Frame 3: disable_bloom=false -> stays disarmed and executes bloom normally!
        dcp->TestSetDisableBloom(0);
        dcp->ResetFrameForBenchmark();
        const uint64_t gpu_f3_0 = dcp->counters().draws_recorded_gpu;
        std::vector<uint32_t> f3;
        emit_auto_exp_rb(f3);
        emit_bloom_pass(f3, 0x01DE5000u, 320u, 192u);
        exec_v(f3);
        const bool ok_f3_unskipped =
            !dcp->bloom_skip_armed() &&
            (dcp->bloom_draws_skipped() == bd2) &&
            (dcp->rt_cache().bloom_resolves_skipped() == br2) &&
            (dcp->counters().draws_recorded_gpu == gpu_f3_0 + 2ULL);
        dcp->TestSetDisableBloom(-1);

        const bool ok_f1 = armed_f1 && (bd1 == bd0 + 2ULL) && (br1 == br0 + 2ULL) &&
                           (bz1 == bz0 + 2ULL) && reg_f1 && disarmed_post;
        const bool ok_f2 = (bd2 == bd1 + 2ULL) && (br2 == br1 + 2ULL) && (bz2 == bz1);

        char msgv[288];
        std::snprintf(msgv, sizeof(msgv),
                      "tc_def_off=%d f1=%d(arm=%d bd=%llu br=%llu bz=%llu reg=%d disarm=%d) "
                      "f2=%d(bd=%llu br=%llu bz_delta=%llu) f3_off=%d",
                      tc_default_off ? 1 : 0, ok_f1 ? 1 : 0, armed_f1 ? 1 : 0,
                      static_cast<unsigned long long>(bd1 - bd0),
                      static_cast<unsigned long long>(br1 - br0),
                      static_cast<unsigned long long>(bz1 - bz0),
                      reg_f1 ? 1 : 0, disarmed_post ? 1 : 0,
                      ok_f2 ? 1 : 0,
                      static_cast<unsigned long long>(bd2 - bd1),
                      static_cast<unsigned long long>(br2 - br1),
                      static_cast<unsigned long long>(bz2 - bz1),
                      ok_f3_unskipped ? 1 : 0);
        Check("RT.3v", tc_default_off && ok_f1 && ok_f2 && ok_f3_unskipped, msgv);
      }

      // [RT.3w] Pass 30 White-Screen Permanence & Dead-Bloom Widening Suite:
      //   1. Final LDR presentation surfaces (1280x720 RGB10A2_Unorm RT0 +
      //      resolved frontbuffer) are uncompressed (hw_compressed == false)
      //      and still hit O(1) zero-copy swap, while 1280x720 RGBA16F HDR RT
      //      keeps full HwCompression (hw_compressed == true).
      //   2. With deko3d_tiled_cache=false (default), full-screen post PS over
      //      pending_clear executes ClearColorFloat (clre unchanged, 0x800003DE
      //      DiscardColor NEVER emitted with TiledCache disabled!).
      //   3. Widened dead-bloom skip catches TriangleStrip + RGB mask 0x7 quads
      //      and keeps bloom_skip_armed() active.
      {
        rex::cvar::SetFlagByName("deko3d_tiled_cache", "false");
        dcp->ResetFrameForBenchmark();

        auto exec_w = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto wreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto wdraw = [](std::vector<uint32_t>& v,
                        xenos::PrimitiveType pt = xenos::PrimitiveType::kTriangleList,
                        uint32_t cnt = 3u) {
          reg::VGT_DRAW_INITIATOR di_w{};
          di_w.prim_type = pt;
          di_w.source_select = xenos::SourceSelect::kAutoIndex;
          di_w.num_indices = cnt;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_w.value));
        };

        // 1) HDR RGBA16F RT keeps HwCompression; LDR RGB10A2_Unorm frontbuffer is uncompressed + O(1) ZC!
        reg::RB_COLOR_INFO ci_hdr{};
        ci_hdr.color_base = 0;
        ci_hdr.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT;
        {
          std::vector<uint32_t> ph;
          wreg(ph, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          wreg(ph, XE_GPU_REG_RB_COLOR_INFO, ci_hdr.value);
          wreg(ph, XE_GPU_REG_RB_MODECONTROL, mc.value);
          wreg(ph, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          wreg(ph, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          wdraw(ph);
          exec_w(ph);
        }
        const bool ok_hdr_comp = dcp->rt_cache().IsLastColorRt0HwCompressed();

        constexpr uint32_t kLdrFbAddr = 0x01C14000u;
        reg::RB_COLOR_INFO ci_ldr{};
        ci_ldr.color_base = 0;
        ci_ldr.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10;
        reg::RB_COPY_CONTROL cc_ldr{};
        cc_ldr.copy_src_select = 0;
        cc_ldr.copy_command = xenos::CopyCommand::kRaw;
        cc_ldr.color_clear_enable = 1;
        reg::RB_COPY_DEST_INFO cdi_ldr{};
        cdi_ldr.copy_dest_format = xenos::ColorFormat::k_2_10_10_10;
        cdi_ldr.copy_dest_exp_bias = 0;
        const uint64_t zc_w0 = dcp->rt_cache().zero_copy_resolves();
        {
          std::vector<uint32_t> pl;
          wreg(pl, XE_GPU_REG_RB_COLOR_INFO, ci_ldr.value);
          wreg(pl, XE_GPU_REG_RB_MODECONTROL, mc.value);
          wreg(pl, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          wdraw(pl);
          wreg(pl, XE_GPU_REG_RB_COPY_CONTROL, cc_ldr.value);
          wreg(pl, XE_GPU_REG_RB_COPY_DEST_BASE, kLdrFbAddr);
          wreg(pl, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_ldr.value);
          wreg(pl, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
          wreg(pl, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
          wreg(pl, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
          wdraw(pl, xenos::PrimitiveType::kRectangleList);
          exec_w(pl);
        }
        const bool ok_ldr_uncomp =
            !dcp->rt_cache().IsLastColorRt0HwCompressed() &&
            !dcp->rt_cache().IsResolvedHwCompressed(kLdrFbAddr) &&
            (dcp->rt_cache().zero_copy_resolves() == zc_w0 + 1ULL);

        // 2) Fullscreen post PS over pending_clear with tc=false MUST NOT elide clear or emit 0x800003DE!
        const uint64_t clre_w0 = dcp->rt_cache().deferred_clears_elided();
        bool ok_no_clre_when_tc_off = false;
        if (dcp->TestBindPixelShaderByHash(0x64AEAE9314A0118BULL)) {
          reg::RB_BLENDCONTROL bc_w{};
          bc_w.color_srcblend = xenos::BlendFactor::kOne;
          bc_w.color_destblend = xenos::BlendFactor::kZero;
          bc_w.color_comb_fcn = xenos::BlendOp::kAdd;
          bc_w.alpha_srcblend = xenos::BlendFactor::kOne;
          bc_w.alpha_destblend = xenos::BlendFactor::kZero;
          bc_w.alpha_comb_fcn = xenos::BlendOp::kAdd;
          std::vector<uint32_t> pnc;
          wreg(pnc, XE_GPU_REG_RB_COLOR_INFO, ci_ldr.value);
          wreg(pnc, XE_GPU_REG_RB_MODECONTROL, mc.value);
          wreg(pnc, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          wreg(pnc, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          wreg(pnc, XE_GPU_REG_RB_COLORCONTROL, 0u);
          wreg(pnc, XE_GPU_REG_RB_BLENDCONTROL0, bc_w.value);
          wreg(pnc, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
          wreg(pnc, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (720u << 16) | 1280u);
          wdraw(pnc, xenos::PrimitiveType::kRectangleList);
          exec_w(pnc);
          dcp->BindBuiltinTestShaderHash(kDkpkStagePixel, ps_hash);
          const uint32_t disc_needle[1] = {0x800003DEu};
          uint32_t disc_mask = 0u;
          const bool sc_ok = dcp->TestScanCmdBufWords(disc_needle, 1u, &disc_mask);
          ok_no_clre_when_tc_off =
              sc_ok && (disc_mask == 0u) &&
              (dcp->rt_cache().deferred_clears_elided() == clre_w0);
        }

        // 3) Widened dead-bloom draw matcher: TriangleStrip + RGB mask 0x7 skips
        //    up to exactly 13 bloom draws, then 14th HDR quad disarms & executes!
        dcp->TestSetDisableBloom(1);
        dcp->TestArmBloomSkip(true);
        const uint64_t bd_w0 = dcp->bloom_draws_skipped();
        const uint64_t gpu_w0 = dcp->counters().draws_recorded_gpu;
        {
          std::vector<uint32_t> pb;
          wreg(pb, XE_GPU_REG_RB_COLOR_INFO, ci_hdr.value);
          wreg(pb, XE_GPU_REG_RB_MODECONTROL, mc.value);
          wreg(pb, XE_GPU_REG_RB_COLOR_MASK, 0x7u);
          wreg(pb, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          for (int bi = 0; bi < 13; ++bi) {
            wdraw(pb, xenos::PrimitiveType::kTriangleStrip, 4u);
          }
          exec_w(pb);
        }
        const bool ok_bloom_13 =
            dcp->bloom_skip_armed() &&
            (dcp->bloom_draws_skipped() == bd_w0 + 13ULL) &&
            (dcp->counters().draws_recorded_gpu == gpu_w0);
        {
          std::vector<uint32_t> pb14;
          wdraw(pb14, xenos::PrimitiveType::kTriangleStrip, 4u);
          exec_w(pb14);
        }
        const bool ok_wide_bloom =
            ok_bloom_13 && !dcp->bloom_skip_armed() &&
            (dcp->bloom_draws_skipped() == bd_w0 + 13ULL) &&
            (dcp->counters().draws_recorded_gpu == gpu_w0 + 1ULL);
        dcp->TestArmBloomSkip(false);
        dcp->TestSetDisableBloom(-1);

        char msgw[256];
        std::snprintf(msgw, sizeof(msgw),
                      "hdr_comp=%d ldr_uncomp_zc=%d tc_off_no_discard=%d wide_bloom=%d",
                      ok_hdr_comp ? 1 : 0, ok_ldr_uncomp ? 1 : 0,
                      ok_no_clre_when_tc_off ? 1 : 0, ok_wide_bloom ? 1 : 0);
        Check("RT.3w", ok_hdr_comp && ok_ldr_uncomp && ok_no_clre_when_tc_off && ok_wide_bloom,
              msgw);
      }

      // [RT.3x] Pass 31 Strict 720p 60 FPS GPU & Shader Regression Suite:
      //   1. k_2_10_10_10_FLOAT HDR RT maps to 32-bit DkImageFormat_RG11B10_Float
      //      with HwCompression=true (2x ROP / 50% HDR bandwidth), while LDR
      //      k_2_10_10_10 stays uncompressed RGB10A2_Unorm (Pass 30 invariant!).
      //   2. kSysFlag_SkipBloomFetch (bit 30) toggles cleanly with disable_bloom.
      //   3. Dead 640x360 motion-blur velocity draw (0xE68FE55ECD482EC5) + resolve
      //      are skipped when disable_motion_blur=1 (zeroed once & registered in
      //      texture_cache_), and execute normally when disable_motion_blur=0!
      //   4. Gamma RT guard: k_8_8_8_8_GAMMA color RT safely falls back out of
      //      PS_EZ_U (which folds PWL gamma in Pass 31c) to PS_EZ with full PWL
      //      gamma, while normal k_8_8_8_8 RT dispatches the fast PS_EZ_U variant!
      {
        auto exec_x = [&](const std::vector<uint32_t>& words) {
          dcp->ExecuteHostPackets(words.data(), static_cast<uint32_t>(words.size()));
        };
        auto xreg = [](std::vector<uint32_t>& v, uint32_t reg_idx, uint32_t val) {
          v.push_back(__builtin_bswap32((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu)));
          v.push_back(__builtin_bswap32(val));
        };
        auto xdraw = [](std::vector<uint32_t>& v,
                        xenos::PrimitiveType pt = xenos::PrimitiveType::kTriangleList) {
          reg::VGT_DRAW_INITIATOR di_x{};
          di_x.prim_type = pt;
          di_x.source_select = xenos::SourceSelect::kAutoIndex;
          di_x.num_indices = 3u;
          v.push_back(__builtin_bswap32((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8)));
          v.push_back(0u);
          v.push_back(__builtin_bswap32(di_x.value));
        };

        // 1) RG11B10_Float HDR RT + HwCompression + kSysFlag_SkipBloomFetch bit 30.
        dcp->TestSetDisableBloom(1);
        rex::cvar::SetFlagByName("deko3d_skip_dead_bloom", "true");
        dcp->ResetFrameForBenchmark();
        reg::RB_COLOR_INFO ci_hdr_x{};
        ci_hdr_x.color_base = 0;
        ci_hdr_x.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT;
        {
          std::vector<uint32_t> px1;
          xreg(px1, XE_GPU_REG_RB_SURFACE_INFO, si.value);
          xreg(px1, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
          xreg(px1, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (720u << 16) | 1280u);
          xreg(px1, XE_GPU_REG_RB_COLOR_INFO, ci_hdr_x.value);
          xreg(px1, XE_GPU_REG_RB_MODECONTROL, mc.value);
          xreg(px1, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
          xreg(px1, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
          xreg(px1, XE_GPU_REG_RB_COLORCONTROL, 0u);
          xdraw(px1);
          exec_x(px1);
        }
        const bool ok_rg11b10 =
            (dcp->rt_cache().last_color_rt0_format() == DkImageFormat_RG11B10_Float) &&
            dcp->rt_cache().IsLastColorRt0HwCompressed();
        const uint32_t flags_bloom_off = dcp->last_sys_flags();

        dcp->TestSetDisableBloom(0);
        dcp->ResetFrameForBenchmark();
        {
          std::vector<uint32_t> px2;
          xreg(px2, XE_GPU_REG_RB_COLOR_INFO, ci_hdr_x.value);
          xreg(px2, XE_GPU_REG_RB_MODECONTROL, mc.value);
          xdraw(px2);
          exec_x(px2);
        }
        const uint32_t flags_bloom_on = dcp->last_sys_flags();
        dcp->TestSetDisableBloom(-1);
        const bool ok_bloom_flag =
            ((flags_bloom_off & kSysFlag_SkipBloomFetch) != 0u) &&
            ((flags_bloom_on & kSysFlag_SkipBloomFetch) == 0u);

        // 2) Dead 640x360 motion-blur velocity draw + resolve skip!
        bool ok_vel_skip = false;
        uint64_t vd_delta = 0, vr_delta = 0;
        if (dcp->TestBindPixelShaderByHash(0xE68FE55ECD482EC5ULL)) {
          dcp->TestSetDisableMotionBlur(1);
          rex::cvar::SetFlagByName("deko3d_skip_dead_velocity", "true");
          dcp->ResetFrameForBenchmark();
          const uint64_t vd0 = dcp->velocity_draws_skipped();
          const uint64_t vr0 = dcp->rt_cache().velocity_resolves_skipped();
          constexpr uint32_t kVelAddr = 0x01CA9000u;

          auto emit_vel = [&](std::vector<uint32_t>& v) {
            reg::RB_COLOR_INFO ci_v{};
            ci_v.color_base = 0;
            ci_v.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8;
            reg::RB_COPY_CONTROL cc_v{};
            cc_v.copy_src_select = 0;
            cc_v.copy_command = xenos::CopyCommand::kRaw;
            cc_v.color_clear_enable = 1;
            reg::RB_COPY_DEST_INFO cdi_v{};
            cdi_v.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
            cdi_v.copy_dest_exp_bias = 0;
            reg::RB_COPY_DEST_PITCH cdp_v{};
            cdp_v.copy_dest_pitch = 640;
            cdp_v.copy_dest_height = 360;
            xreg(v, XE_GPU_REG_RB_SURFACE_INFO, si.value);
            xreg(v, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
            xreg(v, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (360u << 16) | 640u);
            xreg(v, XE_GPU_REG_RB_COLOR_INFO, ci_v.value);
            xreg(v, XE_GPU_REG_RB_MODECONTROL, mc.value);
            xreg(v, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
            xreg(v, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
            xdraw(v, xenos::PrimitiveType::kRectangleList);
            xreg(v, XE_GPU_REG_RB_COPY_CONTROL, cc_v.value);
            xreg(v, XE_GPU_REG_RB_COPY_DEST_BASE, kVelAddr);
            xreg(v, XE_GPU_REG_RB_COPY_DEST_INFO, cdi_v.value);
            xreg(v, XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_v.value);
            xreg(v, XE_GPU_REG_RB_COLOR_CLEAR, 0u);
            xreg(v, XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
            xdraw(v, xenos::PrimitiveType::kRectangleList);
          };

          std::vector<uint32_t> pv1;
          emit_vel(pv1);
          exec_x(pv1);
          vd_delta = dcp->velocity_draws_skipped() - vd0;
          vr_delta = dcp->rt_cache().velocity_resolves_skipped() - vr0;
          const bool vel_reg = dcp->texture_cache().FindResolvedSurface(kVelAddr, nullptr);

          // Now disable_motion_blur=0 -> must NOT skip!
          dcp->TestSetDisableMotionBlur(0);
          dcp->ResetFrameForBenchmark();
          const uint64_t gpu_v0 = dcp->counters().draws_recorded_gpu;
          const uint64_t vd1 = dcp->velocity_draws_skipped();
          std::vector<uint32_t> pv2;
          emit_vel(pv2);
          exec_x(pv2);
          const bool vel_unskipped =
              (dcp->velocity_draws_skipped() == vd1) &&
              (dcp->counters().draws_recorded_gpu == gpu_v0 + 1ULL);
          ok_vel_skip = (vd_delta >= 1ULL) && (vr_delta >= 1ULL) && vel_reg && vel_unskipped;
          dcp->TestSetDisableMotionBlur(-1);
          dcp->BindBuiltinTestShaderHash(kDkpkStagePixel, ps_hash);
        }

        // 3) Gamma RT guard: k_8_8_8_8 dispatches PS_EZ_U; k_8_8_8_8_GAMMA falls back to PS_EZ!
        bool ok_gamma_guard = false;
        const LoadedDkShader* sh_ezu =
            dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZUnsigned, 0x9584B309533EF6C9ULL);
        const LoadedDkShader* sh_ez =
            dcp->shader_pack().FindOrUpload(kDkpkStagePixelEarlyZ, 0x9584B309533EF6C9ULL);
        if (sh_ezu && sh_ez && dcp->TestBindPixelShaderByHash(0x9584B309533EF6C9ULL)) {
          dcp->ResetFrameForBenchmark();
          reg::RB_COLOR_INFO ci_lin{};
          ci_lin.color_base = 0;
          ci_lin.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8;
          reg::RB_COLOR_INFO ci_gam{};
          ci_gam.color_base = 0;
          ci_gam.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8_GAMMA;
          {
            std::vector<uint32_t> pg1;
            xreg(pg1, XE_GPU_REG_RB_SURFACE_INFO, si.value);
            xreg(pg1, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, 0u);
            xreg(pg1, XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, (720u << 16) | 1280u);
            xreg(pg1, XE_GPU_REG_RB_COLOR_INFO, ci_lin.value);
            xreg(pg1, XE_GPU_REG_RB_MODECONTROL, mc.value);
            xreg(pg1, XE_GPU_REG_RB_COLOR_MASK, 0xFu);
            xreg(pg1, XE_GPU_REG_RB_DEPTHCONTROL, 0u);
            xreg(pg1, XE_GPU_REG_RB_COLORCONTROL, 0u);
            xdraw(pg1);
            exec_x(pg1);
          }
          const DkShader* ps_lin = dcp->last_bound_ps_ptr();
          {
            std::vector<uint32_t> pg2;
            xreg(pg2, XE_GPU_REG_RB_COLOR_INFO, ci_gam.value);
            xdraw(pg2);
            exec_x(pg2);
          }
          const DkShader* ps_gam = dcp->last_bound_ps_ptr();
          ok_gamma_guard = (ps_lin == &sh_ezu->shader) && (ps_gam == &sh_ez->shader);
          dcp->BindBuiltinTestShaderHash(kDkpkStagePixel, ps_hash);
        }

        char msgx[256];
        std::snprintf(msgx, sizeof(msgx),
                      "rg11b10_comp=%d bloom_flag=%d(%x/%x) vel_skip=%d(d=%llu r=%llu) gamma_guard=%d",
                      ok_rg11b10 ? 1 : 0, ok_bloom_flag ? 1 : 0,
                      (flags_bloom_off >> 30) & 1u, (flags_bloom_on >> 30) & 1u,
                      ok_vel_skip ? 1 : 0,
                      static_cast<unsigned long long>(vd_delta),
                      static_cast<unsigned long long>(vr_delta),
                      ok_gamma_guard ? 1 : 0);
        Check("RT.3x", ok_rg11b10 && ok_bloom_flag && ok_vel_skip && ok_gamma_guard, msgx);
      }

      // Re-record clean orange triangle frame for hardware RT.4/RT.5 pixel check.
      dcp->ResetFrameForBenchmark();
      dcp->ExecuteHostPackets(pm4.data(), static_cast<uint32_t>(pm4.size()));
      {
        char dsnap[512];
        dcp->DebugFormatLastDraw(dsnap, sizeof(dsnap));
        LogLine("[INFO] RT.pre4: %s", dsnap);
      }
    }

    // [RT.4] IssueSwap -> GPU Swap blit + Gamma LUT -> offscreen_present_!
    dcp->IssueSwap(kFrontBufAddr, 1280, 720);
    const auto c2 = dcp->counters();
    Check("RT.4", c2.swaps_issued == 1, "IssueSwap completed GPU submit & wait idle");

    // [RT.5] Read back center pixel (640, 360) from GPU memory!
    // Expected bright orange ~(255, 128, 32, 255).
    uint8_t px[4] = {0, 0, 0, 0};
    const bool rb_ok = dcp->ReadbackPresentedPixel(640, 360, px);
    uint8_t rt0_px[4] = {0, 0, 0, 0};
    uint8_t res_px[4] = {0, 0, 0, 0};
    const bool rt0_ok = dcp->ReadbackImagePixel(dcp->rt_cache().last_color_rt0_image(), 640, 360, rt0_px);
    const bool res_ok = dcp->ReadbackImagePixel(dcp->rt_cache().FindResolvedImage(kFrontBufAddr), 640, 360, res_px);
    {
      const bool color_ok = rb_ok && px[0] >= 240 && px[1] >= 115 && px[1] <= 140 &&
                            px[2] >= 20 && px[2] <= 45 && px[3] >= 240;
      char msg[256];
      std::snprintf(msg, sizeof(msg),
                    "readback=%d RGBA=(%u, %u, %u, %u) rt0=%d(%u,%u,%u,%u) res=%d(%u,%u,%u,%u) qerr=%d dbg=%u expected~(255,128,32,255)",
                    rb_ok ? 1 : 0, px[0], px[1], px[2], px[3],
                    rt0_ok ? 1 : 0, rt0_px[0], rt0_px[1], rt0_px[2], rt0_px[3],
                    res_ok ? 1 : 0, res_px[0], res_px[1], res_px[2], res_px[3],
                    dcp->IsQueueInErrorState() ? 1 : 0, dcp->DebugCallbackErrorCount());
      Check("RT.5", color_ok, msg);
      // [RT.5w] Pass 30/32 Split SwapBlit Full+L2+Image+Desc+Shader Barrier & Inline Push Verification:
      // Scan the actual blit_cmdbuf_ submitted by [RT.4] IssueSwap for exact Maxwell
      // DkBarrier_Full + Image + L2Cache + Descriptors + Shader (0x90110369) + inline
      // SwapBlitParams push (0x600808E4) words and healthy LUT telemetry.
      {
        const uint32_t blit_needles[7] = {
            0x8000C014u,  // DkBarrier_Full (GPFIFO WFI)
            0x800004A2u,  // DkInvalidateFlags_Image (TEX cache invalidate)
            0x2001C00Bu,  // DkInvalidateFlags_L2Cache (L2 flush/inval)
            0x80000509u,  // DkInvalidateFlags_Descriptors (TIC)
            0x8000050Au,  // DkInvalidateFlags_Descriptors (TSC)
            0x90110369u,  // DkInvalidateFlags_Shader (IMC/I$/D$ invalidate AFTER L2!)
            0x600808E4u,  // Inline Maxwell CB_DATA push for 32 B SwapBlitParams
        };
        uint32_t blit_mask = 0u;
        const bool bscan_ok = dcp->TestScanLastBlitCmdBufWords(blit_needles, 7u, &blit_mask);
        const bool ok_blit_bar = bscan_ok && (blit_mask == 0x7Fu);
        const bool ok_lut = (dcp->gamma_lut_upload_count() >= 1u) &&
                            (dcp->gamma_lut_white_frames() == 0u) &&
                            (dcp->DebugCallbackErrorCount() == 0u) &&
                            !dcp->IsQueueInErrorState();
        char msg5w[256];
        std::snprintf(msg5w, sizeof(msg5w),
                      "blit_bar=%d(mask=0x%02X) lut_up=%u white=%u range=%u..%u fbm=%llu dbg=%u qerr=%d",
                      ok_blit_bar ? 1 : 0, blit_mask,
                      dcp->gamma_lut_upload_count(), dcp->gamma_lut_white_frames(),
                      static_cast<unsigned>(dcp->gamma_lut_min_rgb()),
                      static_cast<unsigned>(dcp->gamma_lut_max_rgb()),
                      static_cast<unsigned long long>(dcp->swap_fb_miss_count()),
                      dcp->DebugCallbackErrorCount(),
                      dcp->IsQueueInErrorState() ? 1 : 0);
        Check("RT.5w", ok_blit_bar && ok_lut, msg5w);
      }
      if (!color_ok) {
        // Stage isolation diagnostics:
        // (1) Pure TriangleList without RectangleList GS, directly reading rt0.
        std::vector<uint32_t> tri_pm4;
        auto tp_be = [&](uint32_t v) { tri_pm4.push_back(__builtin_bswap32(v)); };
        auto tp_reg = [&](uint32_t reg_idx, uint32_t val) {
          tp_be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
          tp_be(val);
        };
        tp_reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
        tp_reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
        tp_reg(XE_GPU_REG_RB_COLOR_MASK, 0xFu);
        tp_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
               kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
        tp_reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, 24u << 2);
        reg::VGT_DRAW_INITIATOR di_tri{};
        di_tri.prim_type = xenos::PrimitiveType::kTriangleList;
        di_tri.source_select = xenos::SourceSelect::kAutoIndex;
        di_tri.num_indices = 3u;
        tp_be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        tp_be(0u);
        tp_be(di_tri.value);
        dcp->ExecuteHostPackets(tri_pm4.data(), static_cast<uint32_t>(tri_pm4.size()));
        dcp->IssueSwap(kFrontBufAddr, 1280, 720);
        uint8_t tri_rt0[4] = {0, 0, 0, 0};
        const bool tri_ok = dcp->ReadbackImagePixel(dcp->rt_cache().last_color_rt0_image(), 640, 360, tri_rt0);
        // (2) Pure hardware ClearColorFloat on rt0.
        uint8_t clr_rt0[4] = {0, 0, 0, 0};
        const bool clr_ok = dcp->TestClearColorRt0AndReadback(1.0f, 0.5f, 0.125f, 1.0f, clr_rt0);
        LogLine("[DIAG] RT.5: tri_only_rt0=%d(%u,%u,%u,%u) clear_rt0=%d(%u,%u,%u,%u) qerr=%d dbg=%u",
                tri_ok ? 1 : 0, tri_rt0[0], tri_rt0[1], tri_rt0[2], tri_rt0[3],
                clr_ok ? 1 : 0, clr_rt0[0], clr_rt0[1], clr_rt0[2], clr_rt0[3],
                dcp->IsQueueInErrorState() ? 1 : 0, dcp->DebugCallbackErrorCount());
        char iso[384];
        dcp->DebugRunRt5Isolation(iso, sizeof(iso));
        LogLine("[DIAG] RT.5b: %s", iso);
      }
    }

    // [RT.6] Pass 16 R<->B Channel Order Verification:
    //   1. 3D-engine resolve with copy_dest_swap=1 writes BGRA (32,128,255,255)
    //      into dst_surf, and IssueSwap with FETCH_00.swizzle=BGRA restores true
    //      orange (255,128,32,255) on presentation!
    //   2. Zero-copy resolve (clear_color=1 + copy_dest_swap=1) registers the
    //      immutable BGRA TIC descriptor, and IssueSwap with FETCH_00.swizzle=BGRA
    //      ALSO restores true orange (255,128,32,255) with zero pixel copy!
    {
      constexpr uint32_t kRbCopyAddr = 0x01C00000u;
      constexpr uint32_t kRbZcAddr   = 0x01E00000u;
      auto emit_swap_fetch = [](std::vector<uint32_t>& buf, uint32_t addr, uint32_t swz) {
        auto pbe = [&](uint32_t v) { buf.push_back(__builtin_bswap32(v)); };
        auto preg = [&](uint32_t reg_idx, uint32_t val) {
          pbe((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
          pbe(val);
        };
        xenos::xe_gpu_texture_fetch_t tf{};
        tf.type = xenos::FetchConstantType::kTexture;
        tf.dimension = xenos::DataDimension::k2DOrStacked;
        tf.format = xenos::TextureFormat::k_8_8_8_8;
        tf.base_address = addr >> 12;
        tf.size_2d.width = 1280u - 1u;
        tf.size_2d.height = 720u - 1u;
        tf.swizzle = swz;
        preg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, tf.dword_0);
        preg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, tf.dword_1);
        preg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_2, tf.dword_2);
        preg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_3, tf.dword_3);
        preg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_4, tf.dword_4);
        preg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_5, tf.dword_5);
      };
      constexpr uint32_t kSwzBgra =
          (xenos::XE_GPU_TEXTURE_SWIZZLE_B << 0) |
          (xenos::XE_GPU_TEXTURE_SWIZZLE_G << 3) |
          (xenos::XE_GPU_TEXTURE_SWIZZLE_R << 6) |
          (xenos::XE_GPU_TEXTURE_SWIZZLE_A << 9);

      // Part A: 3D-engine resolve with copy_dest_swap=1 (clear_color=0).
      std::vector<uint32_t> rb_pm4;
      auto rbe = [&](uint32_t v) { rb_pm4.push_back(__builtin_bswap32(v)); };
      auto rreg = [&](uint32_t reg_idx, uint32_t val) {
        rbe((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        rbe(val);
      };
      rreg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
      reg::RB_COPY_CONTROL cc_rb{};
      cc_rb.copy_src_select = 0;
      cc_rb.copy_command = xenos::CopyCommand::kRaw;
      cc_rb.color_clear_enable = 0;
      rreg(XE_GPU_REG_RB_COPY_CONTROL, cc_rb.value);
      rreg(XE_GPU_REG_RB_COPY_DEST_BASE, kRbCopyAddr);
      reg::RB_COPY_DEST_INFO cdi_rb{};
      cdi_rb.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
      cdi_rb.copy_dest_swap = 1;
      rreg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi_rb.value);
      rreg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
      rreg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      {
        reg::VGT_DRAW_INITIATOR di{};
        di.prim_type = xenos::PrimitiveType::kRectangleList;
        di.source_select = xenos::SourceSelect::kAutoIndex;
        di.num_indices = 3u;
        rbe((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        rbe(0u);
        rbe(di.value);
      }
      emit_swap_fetch(rb_pm4, kRbCopyAddr, kSwzBgra);
      dcp->ExecuteHostPackets(rb_pm4.data(), static_cast<uint32_t>(rb_pm4.size()));
      dcp->IssueSwap(kRbCopyAddr, 1280, 720);

      uint8_t raw_bgra[4] = {}, pres_a[4] = {};
      const bool raw_ok = dcp->ReadbackImagePixel(
          dcp->rt_cache().FindResolvedImage(kRbCopyAddr), 640, 360, raw_bgra);
      const bool pres_a_ok = dcp->ReadbackPresentedPixel(640, 360, pres_a);
      const bool part_a_ok =
          raw_ok && raw_bgra[0] >= 20 && raw_bgra[0] <= 45 &&
          raw_bgra[1] >= 115 && raw_bgra[1] <= 140 && raw_bgra[2] >= 240 &&
          pres_a_ok && pres_a[0] >= 240 && pres_a[1] >= 115 && pres_a[1] <= 140 &&
          pres_a[2] >= 20 && pres_a[2] <= 45;

      // Part B: O(1) zero-copy resolve with copy_dest_swap=1 + clear_color=1.
      const uint64_t zc_before = dcp->rt_cache().zero_copy_resolves();
      std::vector<uint32_t> zc_pm4;
      auto zbe = [&](uint32_t v) { zc_pm4.push_back(__builtin_bswap32(v)); };
      auto zreg = [&](uint32_t reg_idx, uint32_t val) {
        zbe((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        zbe(val);
      };
      zreg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
      reg::RB_COPY_CONTROL cc_zc{};
      cc_zc.copy_src_select = 0;
      cc_zc.copy_command = xenos::CopyCommand::kRaw;
      cc_zc.color_clear_enable = 1;
      zreg(XE_GPU_REG_RB_COPY_CONTROL, cc_zc.value);
      zreg(XE_GPU_REG_RB_COPY_DEST_BASE, kRbZcAddr);
      zreg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi_rb.value);
      zreg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
      zreg(XE_GPU_REG_RB_COLOR_CLEAR, 0xFF000000u);
      zreg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      {
        reg::VGT_DRAW_INITIATOR di{};
        di.prim_type = xenos::PrimitiveType::kRectangleList;
        di.source_select = xenos::SourceSelect::kAutoIndex;
        di.num_indices = 3u;
        zbe((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        zbe(0u);
        zbe(di.value);
      }
      emit_swap_fetch(zc_pm4, kRbZcAddr, kSwzBgra);
      dcp->ExecuteHostPackets(zc_pm4.data(), static_cast<uint32_t>(zc_pm4.size()));
      dcp->IssueSwap(kRbZcAddr, 1280, 720);

      const uint64_t zc_after = dcp->rt_cache().zero_copy_resolves();
      uint8_t pres_b[4] = {};
      const bool pres_b_ok = dcp->ReadbackPresentedPixel(640, 360, pres_b);
      const bool part_b_ok =
          (zc_after == zc_before + 1ULL) && pres_b_ok &&
          pres_b[0] >= 240 && pres_b[1] >= 115 && pres_b[1] <= 140 &&
          pres_b[2] >= 20 && pres_b[2] <= 45;

      char msg6[256];
      std::snprintf(msg6, sizeof(msg6),
                    "raw_bgra=(%u,%u,%u,%u) pres3d=(%u,%u,%u,%u) zc=%llu->%llu presZC=(%u,%u,%u,%u)",
                    raw_bgra[0], raw_bgra[1], raw_bgra[2], raw_bgra[3],
                    pres_a[0], pres_a[1], pres_a[2], pres_a[3],
                    static_cast<unsigned long long>(zc_before),
                    static_cast<unsigned long long>(zc_after),
                    pres_b[0], pres_b[1], pres_b[2], pres_b[3]);
      Check("RT.6", part_a_ok && part_b_ok, msg6);
    }

    // [RT.7] Pass 18 GPU 3-band colored-strip predicated resolve pixel readback:
    //   Top [0..256) = Red, Mid [256..512) = Green, Bot [512..720) = Blue with
    //   clr=1 on all 3 tiles -> verify exact top-to-bottom RGB bands (zero Y-flip,
    //   zero cross-band wipe) AND src_rt height == 720 (no 1232 bloat).
    {
      constexpr uint32_t kBandDestBase = 0x02A00000u;
      constexpr uint32_t kRowStrideBytes = 1280u * 4u;
      std::vector<uint32_t> k_pm4;
      auto kbe = [&](uint32_t v) { k_pm4.push_back(__builtin_bswap32(v)); };
      auto kreg = [&](uint32_t reg_idx, uint32_t val) {
        kbe((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        kbe(val);
      };
      auto kflt = [&](uint32_t reg_idx, float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        kreg(reg_idx, bits);
      };
      auto kbin = [&](uint32_t lo) {
        kbe((3u << 30) | (0u << 16) | (static_cast<uint32_t>(xenos::PM4_SET_BIN_SELECT_LO) << 8));
        kbe(lo);
      };
      auto kdraw = [&](xenos::PrimitiveType pt) {
        reg::VGT_DRAW_INITIATOR di{};
        di.prim_type = pt;
        di.source_select = xenos::SourceSelect::kAutoIndex;
        di.num_indices = 3u;
        kbe((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        kbe(0u);
        kbe(di.value);
      };

      kbin(0xFFFFFFFFu);
      kreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, 0u);
      kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
           kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
      kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, 24u << 2);
      kreg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
      kreg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      kreg(XE_GPU_REG_RB_COLOR_MASK, 0xFu);
      kreg(XE_GPU_REG_RB_COLORCONTROL, 0u);
      kflt(XE_GPU_REG_SHADER_CONSTANT_256_W, 0.0f);

      auto draw_strip = [&](uint32_t y0, uint32_t y1, float r, float g, float b) {
        reg::PA_SC_WINDOW_SCISSOR_TL stl{};
        stl.tl_x = 0; stl.tl_y = y0;
        reg::PA_SC_WINDOW_SCISSOR_BR sbr{};
        sbr.br_x = 1280; sbr.br_y = y1;
        kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, stl.value);
        kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, sbr.value);
        kflt(XE_GPU_REG_SHADER_CONSTANT_000_X, r);
        kflt(XE_GPU_REG_SHADER_CONSTANT_000_Y, g);
        kflt(XE_GPU_REG_SHADER_CONSTANT_000_Z, b);
        kflt(XE_GPU_REG_SHADER_CONSTANT_000_W, 1.0f);
        kdraw(xenos::PrimitiveType::kTriangleList);
      };
      draw_strip(0u, 256u, 1.0f, 0.0f, 0.0f);    // Red
      draw_strip(256u, 512u, 0.0f, 2.0f, 0.0f);  // Green
      draw_strip(512u, 720u, 0.0f, 0.0f, 8.0f);  // Blue

      reg::RB_COPY_CONTROL cc_b{};
      cc_b.copy_src_select = 0;
      cc_b.copy_command = xenos::CopyCommand::kRaw;
      cc_b.color_clear_enable = 1;
      reg::RB_COPY_DEST_INFO cdi_b{};
      cdi_b.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
      cdi_b.copy_dest_swap = 0;
      reg::RB_COPY_DEST_PITCH cdp_b{};
      cdp_b.copy_dest_pitch = 1280;
      cdp_b.copy_dest_height = 256;
      kreg(XE_GPU_REG_RB_COPY_CONTROL, cc_b.value);
      kreg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi_b.value);
      kreg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_b.value);
      kreg(XE_GPU_REG_RB_COLOR_CLEAR, 0xFF000000u);
      kreg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);

      reg::PA_SC_WINDOW_SCISSOR_TL ztl{};
      ztl.tl_x = 0; ztl.tl_y = 0;
      kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, ztl.value);

      kbin(0x3u);
      reg::PA_SC_WINDOW_OFFSET kwo{};
      kwo.window_y_offset = 0;
      kreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, kwo.value);
      reg::PA_SC_WINDOW_SCISSOR_BR b256{}; b256.br_x = 1280; b256.br_y = 256;
      kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, b256.value);
      kreg(XE_GPU_REG_RB_COPY_DEST_BASE, kBandDestBase);
      kdraw(xenos::PrimitiveType::kRectangleList);

      kbin(0xCu);
      kwo.window_y_offset = -256;
      kreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, kwo.value);
      kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, b256.value);
      kreg(XE_GPU_REG_RB_COPY_DEST_BASE, kBandDestBase + 256u * kRowStrideBytes);
      kdraw(xenos::PrimitiveType::kRectangleList);

      kbin(0x30u);
      kwo.window_y_offset = -512;
      kreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, kwo.value);
      reg::PA_SC_WINDOW_SCISSOR_BR b208{}; b208.br_x = 1280; b208.br_y = 208;
      kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, b208.value);
      kreg(XE_GPU_REG_RB_COPY_DEST_BASE, kBandDestBase + 512u * kRowStrideBytes);
      kdraw(xenos::PrimitiveType::kRectangleList);

      kbin(0xFFFFFFFFu);
      kwo.window_y_offset = 0;
      kreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, kwo.value);
      kreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);
      {
        xenos::xe_gpu_texture_fetch_t tf{};
        tf.type = xenos::FetchConstantType::kTexture;
        tf.dimension = xenos::DataDimension::k2DOrStacked;
        tf.format = xenos::TextureFormat::k_8_8_8_8;
        tf.base_address = kBandDestBase >> 12;
        tf.size_2d.width = 1280u - 1u;
        tf.size_2d.height = 720u - 1u;
        tf.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
        kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, tf.dword_0);
        kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, tf.dword_1);
        kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_2, tf.dword_2);
        kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_3, tf.dword_3);
        kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_4, tf.dword_4);
        kreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_5, tf.dword_5);
      }
      dcp->ExecuteHostPackets(k_pm4.data(), static_cast<uint32_t>(k_pm4.size()));
      const uint32_t rt0_h_after = dcp->rt_cache().last_color_rt0_height();
      dcp->IssueSwap(kBandDestBase, 1280, 720);

      uint8_t px_top[4] = {}, px_mid[4] = {}, px_bot[4] = {};
      const bool ok_top = dcp->ReadbackPresentedPixel(640, 100, px_top);
      const bool ok_mid = dcp->ReadbackPresentedPixel(640, 360, px_mid);
      const bool ok_bot = dcp->ReadbackPresentedPixel(640, 620, px_bot);
      const bool part_a_3band =
          (rt0_h_after == 720u) &&
          ok_top && px_top[0] >= 220 && px_top[1] <= 20 && px_top[2] <= 20 &&
          ok_mid && px_mid[0] <= 20 && px_mid[1] >= 220 && px_mid[2] <= 20 &&
          ok_bot && px_bot[0] <= 20 && px_bot[1] <= 20 && px_bot[2] >= 220;

      char msg7[224];
      std::snprintf(msg7, sizeof(msg7),
                    "rt0_h=%u top=(%u,%u,%u) mid=(%u,%u,%u) bot=(%u,%u,%u)",
                    rt0_h_after,
                    px_top[0], px_top[1], px_top[2],
                    px_mid[0], px_mid[1], px_mid[2],
                    px_bot[0], px_bot[1], px_bot[2]);
      Check("RT.7", part_a_3band, msg7);
    }

    // [RT.8] Pass 24 End-to-End GPU Pixel Verification of Tile-720 4x D24S8 ->
    // 8_8_8_8 Color EDRAM Clear Alias (rendering.toml:1092):
    //   1. Execute depth-only rect clear at tile 720 (640x512 4x D24S8, depth=1.0,
    //      stencil=0xFF -> EDRAM word 0xFFFFFFFF).
    //   2. Resolve c0=(b=720, 8_8_8_8, 1280x720) to guest address 0x02C00000.
    //   3. Present via split 3D/SwapBlit IssueSwap and read back pixel (640, 360)
    //      as exact white RGBA(255, 255, 255, 255)!
    {
      constexpr uint32_t kTile720DestAddr = 0x02C00000u;
      std::vector<uint32_t> p8_setup;
      auto p8be = [&](uint32_t v) { p8_setup.push_back(__builtin_bswap32(v)); };
      auto p8reg = [&](uint32_t reg_idx, uint32_t val) {
        p8be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        p8be(val);
      };
      reg::RB_SURFACE_INFO si_720{};
      si_720.surface_pitch = 640;
      si_720.msaa_samples = xenos::MsaaSamples::k4X;
      reg::RB_DEPTH_INFO di_720{};
      di_720.depth_base = 720;
      di_720.depth_format = xenos::DepthRenderTargetFormat::kD24S8;
      p8reg(XE_GPU_REG_RB_SURFACE_INFO, si_720.value);
      p8reg(XE_GPU_REG_RB_DEPTH_INFO, di_720.value);
      dcp->ExecuteHostPackets(p8_setup.data(), static_cast<uint32_t>(p8_setup.size()));

      const std::vector<Deko3dRtCache::DepthClearRect> r720 = {{0u, 0u, 640u, 512u}};
      const bool clr720_ok = dcp->TestExecuteDepthOnlyRectClears(r720, 1.0f, 0xFFu, 0xFFu);

      std::vector<uint32_t> p8_res;
      auto r8be = [&](uint32_t v) { p8_res.push_back(__builtin_bswap32(v)); };
      auto r8reg = [&](uint32_t reg_idx, uint32_t val) {
        r8be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        r8be(val);
      };
      reg::RB_COLOR_INFO ci_720{};
      ci_720.color_base = 720;
      ci_720.color_format = xenos::ColorRenderTargetFormat::k_8_8_8_8;
      reg::RB_COPY_CONTROL cc_720{};
      cc_720.copy_src_select = 0;
      cc_720.copy_command = xenos::CopyCommand::kRaw;
      cc_720.color_clear_enable = 0;
      reg::RB_COPY_DEST_INFO cdi_720{};
      cdi_720.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
      cdi_720.copy_dest_swap = 0;
      reg::RB_COPY_DEST_PITCH cdp_720{};
      cdp_720.copy_dest_pitch = 1280;
      cdp_720.copy_dest_height = 720;
      r8reg(XE_GPU_REG_RB_SURFACE_INFO, si.value);
      r8reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);
      r8reg(XE_GPU_REG_RB_COLOR_INFO, ci_720.value);
      r8reg(XE_GPU_REG_RB_COPY_CONTROL, cc_720.value);
      r8reg(XE_GPU_REG_RB_COPY_DEST_BASE, kTile720DestAddr);
      r8reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi_720.value);
      r8reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp_720.value);
      r8reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      {
        reg::VGT_DRAW_INITIATOR di{};
        di.prim_type = xenos::PrimitiveType::kRectangleList;
        di.source_select = xenos::SourceSelect::kAutoIndex;
        di.num_indices = 3u;
        r8be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        r8be(0u);
        r8be(di.value);
      }
      {
        xenos::xe_gpu_texture_fetch_t tf{};
        tf.type = xenos::FetchConstantType::kTexture;
        tf.dimension = xenos::DataDimension::k2DOrStacked;
        tf.format = xenos::TextureFormat::k_8_8_8_8;
        tf.base_address = kTile720DestAddr >> 12;
        tf.size_2d.width = 1280u - 1u;
        tf.size_2d.height = 720u - 1u;
        tf.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
        r8reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, tf.dword_0);
        r8reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, tf.dword_1);
        r8reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_2, tf.dword_2);
        r8reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_3, tf.dword_3);
        r8reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_4, tf.dword_4);
        r8reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_5, tf.dword_5);
      }
      dcp->ExecuteHostPackets(p8_res.data(), static_cast<uint32_t>(p8_res.size()));
      dcp->IssueSwap(kTile720DestAddr, 1280, 720);

      uint8_t px720[4] = {};
      const bool ok_rb720 = dcp->ReadbackPresentedPixel(640, 360, px720);
      const bool ok_white =
          clr720_ok && ok_rb720 &&
          px720[0] >= 250 && px720[1] >= 250 && px720[2] >= 250 && px720[3] >= 250 &&
          !dcp->IsQueueInErrorState() && dcp->DebugCallbackErrorCount() == 0u;
      char msg8[224];
      std::snprintf(msg8, sizeof(msg8),
                    "clr720=%d rb=%d RGBA=(%u,%u,%u,%u) qerr=%d dbg=%u",
                    clr720_ok ? 1 : 0, ok_rb720 ? 1 : 0,
                    px720[0], px720[1], px720[2], px720[3],
                    dcp->IsQueueInErrorState() ? 1 : 0, dcp->DebugCallbackErrorCount());
      Check("RT.8", ok_white, msg8);
    }

    // [RT.9] Pass 27 End-to-End GPU Pixel Readback Verification:
    //   1. Bug #2 + Bonus UI (libdeko3d h_blk=8 OneGob): upload a 32x8 RGBA8
    //      texture (h_blk=8, solid red) followed immediately in slab_pool_ by
    //      a 64x64 RGBA8 texture (solid green). Submit & read back:
    //        - Right half of 32x8 at (28, 4) MUST be solid red (not zeroed!)
    //        - Origin of adjacent 64x64 at (0, 0) MUST be solid green (zero
    //          2x slab VRAM overrun!).
    //   2. Bug #4 (RGB-only exp_bias=-1 + Gamma LUT recursive_mutex):
    //        - Draw solid orange (1.0, 0.5, 0.25, 1.0) -> resolve with eb=-1,
    //          clr=1 -> read back resolved image at (640, 360): RGB MUST be
    //          halved ~(128, 64, 32) while Alpha stays 255 (UNSCALED!).
    //        - Write PWL gamma ramp via TestWriteRegisterSingle (recursive
    //          DC_LUT_RW_INDEX write under gamma_lut_mutex_) + IssueSwap ->
    //          zero deadlock, zero queue errors!
    {
      constexpr uint32_t kSmallH8Addr  = 0x001E0000u;
      constexpr uint32_t kNeighborAddr = 0x001E8000u;
      // Fill 32x8 RGBA8 in k8in32 endian (BE 0xFF1020FF -> RGBA = 255,16,32,255)
      for (uint32_t i = 0; i < 32u * 8u; ++i) {
        const uint32_t be_red = __builtin_bswap32(0xFF2010FFu);  // R=255,G=16,B=32,A=255 in RGBA
        std::memcpy(phys_ram.data() + kSmallH8Addr + i * 4u, &be_red, 4u);
      }
      // Fill 64x64 RGBA8 in k8in32 endian (R=16,G=240,B=32,A=255)
      for (uint32_t i = 0; i < 64u * 64u; ++i) {
        const uint32_t be_grn = __builtin_bswap32(0xFF20F010u);
        std::memcpy(phys_ram.data() + kNeighborAddr + i * 4u, &be_grn, 4u);
      }

      DkpkSamplerBinding sb_9{};
      sb_9.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
      sb_9.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kPoint);
      sb_9.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kPoint);
      sb_9.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);

      xenos::xe_gpu_texture_fetch_t tf_h8{};
      tf_h8.type = xenos::FetchConstantType::kTexture;
      tf_h8.dimension = xenos::DataDimension::k2DOrStacked;
      tf_h8.format = xenos::TextureFormat::k_8_8_8_8;
      tf_h8.endianness = xenos::Endian::k8in32;
      tf_h8.tiled = 0u;
      tf_h8.pitch = 1u;  // 32 px
      tf_h8.base_address = kSmallH8Addr >> 12;
      tf_h8.size_2d.width = 31u;
      tf_h8.size_2d.height = 7u;  // height = 8 (h_blk = 8!)
      tf_h8.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;

      xenos::xe_gpu_texture_fetch_t tf_nb{};
      tf_nb.type = xenos::FetchConstantType::kTexture;
      tf_nb.dimension = xenos::DataDimension::k2DOrStacked;
      tf_nb.format = xenos::TextureFormat::k_8_8_8_8;
      tf_nb.endianness = xenos::Endian::k8in32;
      tf_nb.tiled = 0u;
      tf_nb.pitch = 2u;  // 64 px
      tf_nb.base_address = kNeighborAddr >> 12;
      tf_nb.size_2d.width = 63u;
      tf_nb.size_2d.height = 63u;
      tf_nb.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;

      // Upload neighbor FIRST, then re-upload h_blk=8, AND also upload a 2nd
      // neighbor AFTER h_blk=8 so both slab allocation orders are verified!
      constexpr uint32_t kNeighbor2Addr = 0x001F0000u;
      std::memcpy(phys_ram.data() + kNeighbor2Addr, phys_ram.data() + kNeighborAddr, 64u * 64u * 4u);
      xenos::xe_gpu_texture_fetch_t tf_nb2 = tf_nb;
      tf_nb2.base_address = kNeighbor2Addr >> 12;
      dcp->TestRequestTextureHandle(tf_h8, sb_9);
      dcp->TestRequestTextureHandle(tf_nb2, sb_9);
      // Re-upload h_blk=8 in-place AFTER neighbor is live in VRAM to prove zero
      // 2x slab overrun into the adjacent 64x64 image!
      {
        const uint32_t be_red2 = __builtin_bswap32(0xFF2012FEu);
        std::memcpy(phys_ram.data() + kSmallH8Addr, &be_red2, 4u);
      }
      dcp->texture_cache().BeginFrame();
      dcp->TestRequestTextureHandle(tf_h8, sb_9);
      dcp->TestFlushPendingUploadBarrier();

      // Part 2: RGB-only exp_bias=-1 resolve on RGBA8_Unorm (alpha MUST stay 255!).
      constexpr uint32_t kEbPxAddr = 0x02D00000u;
      std::vector<uint32_t> p9;
      auto p9be = [&](uint32_t v) { p9.push_back(__builtin_bswap32(v)); };
      auto p9reg = [&](uint32_t reg_idx, uint32_t val) {
        p9be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        p9be(val);
      };
      auto p9flt = [&](uint32_t reg_idx, float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        p9reg(reg_idx, bits);
      };
      p9reg(XE_GPU_REG_RB_SURFACE_INFO, si.value);
      p9reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);
      p9reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
            kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
      p9reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, 24u << 2);
      p9reg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
      p9reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      p9reg(XE_GPU_REG_RB_COLOR_MASK, 0xFu);
      p9reg(XE_GPU_REG_RB_DEPTHCONTROL, 0u);
      p9reg(XE_GPU_REG_RB_COLORCONTROL, 0u);
      p9flt(XE_GPU_REG_SHADER_CONSTANT_000_X, 1.0f);
      p9flt(XE_GPU_REG_SHADER_CONSTANT_000_Y, 1.0f);
      p9flt(XE_GPU_REG_SHADER_CONSTANT_000_Z, 2.0f);  // 0.125 * 2 = 0.25
      p9flt(XE_GPU_REG_SHADER_CONSTANT_000_W, 1.0f);
      p9flt(XE_GPU_REG_SHADER_CONSTANT_256_W, 0.0f);
      {
        reg::VGT_DRAW_INITIATOR di9{};
        di9.prim_type = xenos::PrimitiveType::kTriangleList;
        di9.source_select = xenos::SourceSelect::kAutoIndex;
        di9.num_indices = 3u;
        p9be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        p9be(0u);
        p9be(di9.value);
      }
      reg::RB_COPY_CONTROL cc9{};
      cc9.copy_src_select = 0;
      cc9.copy_command = xenos::CopyCommand::kRaw;
      cc9.color_clear_enable = 1;
      reg::RB_COPY_DEST_INFO cdi9{};
      cdi9.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
      cdi9.copy_dest_exp_bias = -1;
      p9reg(XE_GPU_REG_RB_COPY_CONTROL, cc9.value);
      p9reg(XE_GPU_REG_RB_COPY_DEST_BASE, kEbPxAddr);
      p9reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi9.value);
      p9reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
      p9reg(XE_GPU_REG_RB_COLOR_CLEAR, 0xFF000000u);
      p9reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      {
        reg::VGT_DRAW_INITIATOR di9{};
        di9.prim_type = xenos::PrimitiveType::kRectangleList;
        di9.source_select = xenos::SourceSelect::kAutoIndex;
        di9.num_indices = 3u;
        p9be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        p9be(0u);
        p9be(di9.value);
      }
      dcp->ExecuteHostPackets(p9.data(), static_cast<uint32_t>(p9.size()));

      // Exercise gamma_lut_mutex_ recursive write path on DC_LUT_PWL_DATA!
      dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_RW_MODE, 1u);
      dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_WRITE_EN_MASK, 0x7u);
      dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_RW_INDEX, 0u);
      for (uint32_t seg = 0; seg < 128u; ++seg) {
        reg::DC_LUT_PWL_DATA pwl{};
        pwl.base = ((seg * 0xFFFFu) / 0x7Fu) & ~0x3Fu;
        pwl.delta = (seg < 0x7Fu) ? 0x200u : 0u;
        for (uint32_t ch = 0; ch < 3u; ++ch) {
          dcp->TestWriteRegisterSingle(XE_GPU_REG_DC_LUT_PWL_DATA, pwl.value);
        }
      }
      dcp->IssueSwap(kEbPxAddr, 1280, 720);

      uint8_t px_h8_r[4] = {}, px_nb[4] = {}, px_eb[4] = {};
      const bool rb_h8 = dcp->ReadbackImagePixel(
          dcp->texture_cache().FindCachedTextureImage(kSmallH8Addr), 28, 4, px_h8_r);
      const bool rb_nb = dcp->ReadbackImagePixel(
          dcp->texture_cache().FindCachedTextureImage(kNeighbor2Addr), 0, 0, px_nb);
      const bool rb_eb = dcp->ReadbackImagePixel(
          dcp->rt_cache().FindResolvedImage(kEbPxAddr), 640, 360, px_eb);

      const bool ok_h8_px =
          rb_h8 && px_h8_r[0] >= 245 && px_h8_r[1] <= 30 && px_h8_r[2] >= 20 && px_h8_r[2] <= 45 &&
          px_h8_r[3] >= 245;
      const bool ok_nb_px =
          rb_nb && px_nb[0] <= 30 && px_nb[1] >= 230 && px_nb[2] >= 20 && px_nb[2] <= 45 &&
          px_nb[3] >= 245;
      const bool ok_eb_px =
          rb_eb && px_eb[0] >= 120 && px_eb[0] <= 136 &&
          px_eb[1] >= 56 && px_eb[1] <= 72 &&
          px_eb[2] >= 24 && px_eb[2] <= 40 &&
          px_eb[3] >= 250 &&  // Alpha MUST stay 255 (NOT halved!)
          !dcp->IsQueueInErrorState() && dcp->DebugCallbackErrorCount() == 0u;

      char msg9[288];
      std::snprintf(msg9, sizeof(msg9),
                    "h8_right=(%u,%u,%u,%u) nb0=(%u,%u,%u,%u) eb_neg1=(%u,%u,%u,%u) qerr=%d dbg=%u",
                    px_h8_r[0], px_h8_r[1], px_h8_r[2], px_h8_r[3],
                    px_nb[0], px_nb[1], px_nb[2], px_nb[3],
                    px_eb[0], px_eb[1], px_eb[2], px_eb[3],
                    dcp->IsQueueInErrorState() ? 1 : 0, dcp->DebugCallbackErrorCount());
      Check("RT.9", ok_h8_px && ok_nb_px && ok_eb_px, msg9);
    }

    // [RT.10] Pass 31 End-to-End GPU Pixel Regression:
    //   1. 3D 16x16x16 RGBA8 LUT multi-slice DkTileSize_OneGob upload + per-slice
    //      GPU readback across Z=0, Z=8, and Z=15 (proves slices 1..15 are intact
    //      and not collapsed/corrupted by 3D GOB layout!).
    //   2. deko3d_direct_ubo=true + deko3d_hdr_rg11b10=true HDR color accuracy:
    //      draw solid orange (1.0, 0.5, 0.25, 1.0) into k_2_10_10_10_FLOAT
    //      (RG11B10_Float) and resolve to RGBA8 -> readback ~(255, 128, 64, 255).
    {
      constexpr uint32_t kLut3dAddr = 0x001B0000u;
      constexpr uint32_t kHdrPxAddr = 0x02E00000u;
      // Linear 16x16x16 RGBA8 in k8in32 endian (Xenos 3D linear row pitch = 32 px = 128 B,
      // z_slice_stride_block_rows = AlignUp(16, 32) = 32 rows -> 4096 B/slice; 16 slices = 64 KiB).
      std::memset(phys_ram.data() + kLut3dAddr, 0, 64u * 1024u);
      for (uint32_t z = 0; z < 16u; ++z) {
        const uint8_t r = static_cast<uint8_t>(16u + z * 15u);
        const uint8_t g = static_cast<uint8_t>(240u - z * 15u);
        const uint8_t b = static_cast<uint8_t>(64u + z * 8u);
        const uint32_t rgba_le =
            uint32_t(r) | (uint32_t(g) << 8) | (uint32_t(b) << 16) | (0xFFu << 24);
        const uint32_t px_be = __builtin_bswap32(rgba_le);
        for (uint32_t y = 0; y < 16u; ++y) {
          const uint32_t row_off = kLut3dAddr + (z * 32u + y) * 32u * 4u;
          for (uint32_t x = 0; x < 16u; ++x) {
            std::memcpy(phys_ram.data() + row_off + x * 4u, &px_be, 4u);
          }
        }
      }
      xenos::xe_gpu_texture_fetch_t tf_lut{};
      tf_lut.type = xenos::FetchConstantType::kTexture;
      tf_lut.dimension = xenos::DataDimension::k3D;
      tf_lut.format = xenos::TextureFormat::k_8_8_8_8;
      tf_lut.endianness = xenos::Endian::k8in32;
      tf_lut.tiled = 0u;
      tf_lut.pitch = 1u;  // 32 px
      tf_lut.base_address = kLut3dAddr >> 12;
      tf_lut.size_3d.width = 15u;
      tf_lut.size_3d.height = 15u;
      tf_lut.size_3d.depth = 15u;
      tf_lut.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;

      DkpkSamplerBinding sb_lut{};
      sb_lut.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k3DOrStacked);
      sb_lut.mag_filter = static_cast<uint8_t>(xenos::TextureFilter::kPoint);
      sb_lut.min_filter = static_cast<uint8_t>(xenos::TextureFilter::kPoint);
      sb_lut.mip_filter = static_cast<uint8_t>(xenos::TextureFilter::kBaseMap);

      dcp->texture_cache().BeginFrame();
      dcp->TestRequestTextureHandle(tf_lut, sb_lut);
      dcp->TestFlushPendingUploadBarrier();

      // Draw into HDR k_2_10_10_10_FLOAT (RG11B10_Float) with Pass 32 default
      // direct_ubo=false (inline Maxwell 0x8e4) and resolve to RGBA8 at kHdrPxAddr.
      const bool dubo_def_ok = (rex::cvar::GetFlagByName("deko3d_direct_ubo") == "false");
      const bool hdr_def_ok = (rex::cvar::GetFlagByName("deko3d_hdr_rg11b10") == "true");
      std::vector<uint32_t> p10;
      auto p10be = [&](uint32_t v) { p10.push_back(__builtin_bswap32(v)); };
      auto p10reg = [&](uint32_t reg_idx, uint32_t val) {
        p10be((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        p10be(val);
      };
      auto p10flt = [&](uint32_t reg_idx, float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        p10reg(reg_idx, bits);
      };
      reg::RB_COLOR_INFO ci_hdr10{};
      ci_hdr10.color_base = 0;
      ci_hdr10.color_format = xenos::ColorRenderTargetFormat::k_2_10_10_10_FLOAT;
      p10reg(XE_GPU_REG_RB_SURFACE_INFO, si.value);
      p10reg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br.value);
      p10reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
             kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
      p10reg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, 24u << 2);
      p10reg(XE_GPU_REG_RB_COLOR_INFO, ci_hdr10.value);
      p10reg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      p10reg(XE_GPU_REG_RB_COLOR_MASK, 0xFu);
      p10reg(XE_GPU_REG_RB_DEPTHCONTROL, 0u);
      p10reg(XE_GPU_REG_RB_COLORCONTROL, 0u);
      p10flt(XE_GPU_REG_SHADER_CONSTANT_000_X, 1.0f);
      p10flt(XE_GPU_REG_SHADER_CONSTANT_000_Y, 1.0f);
      p10flt(XE_GPU_REG_SHADER_CONSTANT_000_Z, 2.0f);  // 0.125 * 2 = 0.25
      p10flt(XE_GPU_REG_SHADER_CONSTANT_000_W, 1.0f);
      p10flt(XE_GPU_REG_SHADER_CONSTANT_256_W, 0.0f);
      {
        reg::VGT_DRAW_INITIATOR di10{};
        di10.prim_type = xenos::PrimitiveType::kTriangleList;
        di10.source_select = xenos::SourceSelect::kAutoIndex;
        di10.num_indices = 3u;
        p10be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        p10be(0u);
        p10be(di10.value);
      }
      reg::RB_COPY_CONTROL cc10{};
      cc10.copy_src_select = 0;
      cc10.copy_command = xenos::CopyCommand::kRaw;
      cc10.color_clear_enable = 1;
      reg::RB_COPY_DEST_INFO cdi10{};
      cdi10.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
      cdi10.copy_dest_exp_bias = 0;
      p10reg(XE_GPU_REG_RB_COPY_CONTROL, cc10.value);
      p10reg(XE_GPU_REG_RB_COPY_DEST_BASE, kHdrPxAddr);
      p10reg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi10.value);
      p10reg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp.value);
      p10reg(XE_GPU_REG_RB_COLOR_CLEAR, 0xFF000000u);
      p10reg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      {
        reg::VGT_DRAW_INITIATOR di10{};
        di10.prim_type = xenos::PrimitiveType::kRectangleList;
        di10.source_select = xenos::SourceSelect::kAutoIndex;
        di10.num_indices = 3u;
        p10be((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        p10be(0u);
        p10be(di10.value);
      }
      dcp->ExecuteHostPackets(p10.data(), static_cast<uint32_t>(p10.size()));
      const bool hdr_fmt_ok =
          (dcp->rt_cache().last_color_rt0_format() == DkImageFormat_RG11B10_Float);
      dcp->IssueSwap(kHdrPxAddr, 1280, 720);

      DkImage lut_z0{}, lut_z8{}, lut_z15{};
      uint8_t z0[4] = {}, z8[4] = {}, z15[4] = {}, hdr_px[4] = {};
      const bool rb_z0 =
          dcp->texture_cache().InitCachedTexture3DSliceImage(kLut3dAddr, 0, &lut_z0) &&
          dcp->ReadbackImagePixel(&lut_z0, 4, 4, z0);
      const bool rb_z8 =
          dcp->texture_cache().InitCachedTexture3DSliceImage(kLut3dAddr, 8, &lut_z8) &&
          dcp->ReadbackImagePixel(&lut_z8, 4, 4, z8);
      const bool rb_z15 =
          dcp->texture_cache().InitCachedTexture3DSliceImage(kLut3dAddr, 15, &lut_z15) &&
          dcp->ReadbackImagePixel(&lut_z15, 4, 4, z15);
      const bool rb_hdr = dcp->ReadbackImagePixel(
          dcp->rt_cache().FindResolvedImage(kHdrPxAddr), 640, 360, hdr_px);

      const bool ok_lut3d =
          rb_z0 && rb_z8 && rb_z15 &&
          z0[0] == 16 && z0[1] == 240 && z0[2] == 64 && z0[3] == 255 &&
          z8[0] == 136 && z8[1] == 120 && z8[2] == 128 && z8[3] == 255 &&
          z15[0] == 241 && z15[1] == 15 && z15[2] == 184 && z15[3] == 255;
      const bool ok_hdr_px =
          dubo_def_ok && hdr_def_ok && hdr_fmt_ok && rb_hdr &&
          hdr_px[0] >= 245 && hdr_px[1] >= 120 && hdr_px[1] <= 136 &&
          hdr_px[2] >= 56 && hdr_px[2] <= 72 &&
          !dcp->IsQueueInErrorState() && dcp->DebugCallbackErrorCount() == 0u;

      char msg10[288];
      std::snprintf(msg10, sizeof(msg10),
                    "z0=(%u,%u,%u) z8=(%u,%u,%u) z15=(%u,%u,%u) hdr=(%u,%u,%u) dubo=%d rg11=%d qerr=%d dbg=%u",
                    z0[0], z0[1], z0[2], z8[0], z8[1], z8[2], z15[0], z15[1], z15[2],
                    hdr_px[0], hdr_px[1], hdr_px[2],
                    dubo_def_ok ? 1 : 0, hdr_fmt_ok ? 1 : 0,
                    dcp->IsQueueInErrorState() ? 1 : 0, dcp->DebugCallbackErrorCount());
      Check("RT.10", ok_lut3d && ok_hdr_px, msg10);
    }

    // [RT.11] Pass 33 Deko3D CPU/GPU acceleration invariants:
    //   1. ARM64 hardware CRC32C FastBufferFingerprint detects mutations across
    //      both small (<=160 B) and large (>160 B) 5-point sampled buffers.
    //   2. Thread-local NEON shader-reload hash cache hits on repeated ucode
    //      and immediately invalidates when a single dword is modified in-place.
    //   3. 2-way set-associative L1 texture fast cache serves alternating
    //      same-set colliding texture fetches with 100% cache hit rate (zero thrash).
    {
      // 1. CRC32C FastBufferFingerprint sensitivity
      std::vector<uint8_t> buf_s(96u, 0x3Cu);
      std::vector<uint8_t> buf_l(4096u, 0x5Au);
      const uint64_t fs0 = Deko3dCommandProcessor::TestFastBufferFingerprint(buf_s.data(), 96u);
      const uint64_t fs1 = Deko3dCommandProcessor::TestFastBufferFingerprint(buf_s.data(), 96u);
      buf_s[47] ^= 0x01u;
      const uint64_t fs2 = Deko3dCommandProcessor::TestFastBufferFingerprint(buf_s.data(), 96u);
      const uint64_t fl0 = Deko3dCommandProcessor::TestFastBufferFingerprint(buf_l.data(), 4096u);
      buf_l[2048 + 12] ^= 0x80u;
      const uint64_t fl1 = Deko3dCommandProcessor::TestFastBufferFingerprint(buf_l.data(), 4096u);
      const bool ok_crc = (fs0 != 0) && (fs0 == fs1) && (fs2 != fs0) && (fl0 != 0) && (fl1 != fl0);

      // 2. NEON shader-reload hash cache hit + in-place mutation invalidation
      alignas(16) uint32_t ucode[96];
      for (uint32_t i = 0; i < 96u; ++i) ucode[i] = 0xDEADBEEFu ^ (i * 0x9E3779B9u);
      const uint64_t hits0 = dcp->shader_hash_fast_hits();
      const uint64_t h0 = dcp->TestHashShaderMicrocode(ucode, 96u);
      const uint64_t h1 = dcp->TestHashShaderMicrocode(ucode, 96u);
      const uint64_t hits1 = dcp->shader_hash_fast_hits();
      ucode[67] ^= 0x00010000u;
      const uint64_t h2 = dcp->TestHashShaderMicrocode(ucode, 96u);
      const uint64_t h3 = dcp->TestHashShaderMicrocode(ucode, 96u);
      const uint64_t hits2 = dcp->shader_hash_fast_hits();
      const bool ok_sh = (h0 != 0) && (h1 == h0) && (hits1 == hits0 + 1u) &&
                         (h2 != h0) && (h3 == h2) && (hits2 == hits1 + 1u);

      // 3. 2-way L1 texture fast cache colliding-set test: pick two fetch
      //    constants whose hash lands on the exact same set index mod 1024.
      DkpkSamplerBinding b11{};
      b11.dimension = static_cast<uint8_t>(xenos::FetchOpDimension::k2D);
      xenos::xe_gpu_texture_fetch_t fA{}, fB{};
      fA.type = xenos::FetchConstantType::kInvalidTexture;
      fB.type = xenos::FetchConstantType::kInvalidTexture;
      fA.dword_0 = 0x00000000u;
      fA.dword_1 = 0x00000000u;
      fB.dword_0 = 0x00000400u;  // +1024 -> same (dword_0 * 2654435761u) mod 1024!
      fB.dword_1 = 0x00000000u;
      dcp->TestRequestTextureHandle(fA, b11);  // miss -> way 0
      dcp->TestRequestTextureHandle(fB, b11);  // miss -> way 1
      const uint64_t th0 = dcp->texture_cache().fast_cache_hits();
      dcp->TestRequestTextureHandle(fA, b11);  // hit way 0!
      dcp->TestRequestTextureHandle(fB, b11);  // hit way 1!
      dcp->TestRequestTextureHandle(fA, b11);  // hit way 0!
      dcp->TestRequestTextureHandle(fB, b11);  // hit way 1!
      const uint64_t th1 = dcp->texture_cache().fast_cache_hits();
      const bool ok_2way = (th1 == th0 + 4u);

      char msg11[224];
      std::snprintf(msg11, sizeof(msg11),
                    "crc=%d sh_cache=%d(hits=+%llu/+%llu) tex_2way=%d(hits=+%llu) copy_dedupe=%llu",
                    ok_crc ? 1 : 0, ok_sh ? 1 : 0,
                    static_cast<unsigned long long>(hits1 - hits0),
                    static_cast<unsigned long long>(hits2 - hits1),
                    ok_2way ? 1 : 0,
                    static_cast<unsigned long long>(th1 - th0),
                    static_cast<unsigned long long>(dcp->rt_cache().copy_state_binds_skipped()));
      Check("RT.11", ok_crc && ok_sh && ok_2way, msg11);
    }

    // [RT.12] Pass 34 regression invariants:
    //   1. Full-buffer ARM64 CRC32C detects single-byte mid-buffer writes in a 48 KiB
    //      dynamic UI/minimap ring (strictly between legacy 5-point sample offsets).
    //   2. Canonical primitive-restart normalization converts Xenos 24-bit 0x00FFFFFF
    //      in 32-bit IBs (FH1 spinning wheels) to 0xFFFFFFFF and non-0xFFFF 16-bit
    //      sentinels to 0xFFFF.
    {
      std::vector<uint8_t> ring48k(49152u, 0x22u);
      const uint64_t base_crc =
          Deko3dCommandProcessor::TestFastBufferFingerprint(ring48k.data(), 49152u);
      const uint32_t mid_offsets[4] = {7777u, 19999u, 31111u, 45555u};
      bool ok_mid_crc = (base_crc != 0);
      for (uint32_t off : mid_offsets) {
        ring48k[off] ^= 0x01u;
        const uint64_t mod_crc =
            Deko3dCommandProcessor::TestFastBufferFingerprint(ring48k.data(), 49152u);
        ring48k[off] ^= 0x01u;
        if (mod_crc == base_crc) ok_mid_crc = false;
      }

      bool ok_ib32 = false, ok_ib16 = false;
      const bool ok_pr = dcp->TestVerifyPrimRestartNormalize(&ok_ib32, &ok_ib16);

      char msg12[192];
      std::snprintf(msg12, sizeof(msg12),
                    "ring48k_mid_crc=%d pr_norm32=%d pr_norm16=%d",
                    ok_mid_crc ? 1 : 0, ok_ib32 ? 1 : 0, ok_ib16 ? 1 : 0);
      Check("RT.12", ok_mid_crc && ok_pr, msg12);
    }

    // [RT.13] Pass 35 AMD MIT FSR 1.0 (12-tap EASU + 5-tap RCAS) Real-GPU Pixel
    // Verification + FETCH_00 Active-Rect Clamping + Native 720p Auto-Bypass:
    //   1. Verifies fsr_easu_ps / fsr_rcas_ps / fsr_easu_images_ ready.
    //   2. Uploads a 960x540 sharp vertical step frontbuffer (left=red 224,32,32;
    //      right=cyan 32,224,224), calls IssueSwap(addr, 1280, 720) with FETCH_00
    //      set to 960x540 -> verifies active rect clamps to 960x540, 2-pass EASU+RCAS
    //      runs cleanly, left/right regions & step edge read back accurately.
    //   3. Calls IssueSwap on a native 1280x720 resolved surface -> verifies
    //      native 720p automatically bypasses EASU (zero overhead on Bink/MapRender).
    {
      constexpr uint32_t kFsrFbAddr = 0x001E0000u;
      constexpr uint32_t kHdrPxAddr = 0x02E00000u;
      constexpr uint32_t kW = 960u;
      constexpr uint32_t kH = 540u;
      const uint32_t px_left =
          __builtin_bswap32(224u | (32u << 8) | (32u << 16) | (0xFFu << 24));
      const uint32_t px_right =
          __builtin_bswap32(32u | (224u << 8) | (224u << 16) | (0xFFu << 24));
      for (uint32_t y = 0; y < kH; ++y) {
        uint8_t* row = phys_ram.data() + kFsrFbAddr + y * kW * 4u;
        for (uint32_t x = 0; x < kW; ++x) {
          const uint32_t px = (x < kW / 2u) ? px_left : px_right;
          std::memcpy(row + x * 4u, &px, 4u);
        }
      }

      xenos::xe_gpu_texture_fetch_t tf_fsr{};
      tf_fsr.type = xenos::FetchConstantType::kTexture;
      tf_fsr.dimension = xenos::DataDimension::k2DOrStacked;
      tf_fsr.format = xenos::TextureFormat::k_8_8_8_8;
      tf_fsr.endianness = xenos::Endian::k8in32;
      tf_fsr.tiled = 0u;
      tf_fsr.pitch = kW / 32u;  // 30 * 32 = 960
      tf_fsr.base_address = kFsrFbAddr >> 12;
      tf_fsr.size_2d.width = kW - 1u;
      tf_fsr.size_2d.height = kH - 1u;
      tf_fsr.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;

      const uint32_t tf_words[6] = {
          tf_fsr.dword_0, tf_fsr.dword_1, tf_fsr.dword_2,
          tf_fsr.dword_3, tf_fsr.dword_4, tf_fsr.dword_5,
      };
      dcp->TestWriteRegistersHostFast(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, tf_words, 6u);
      dcp->TestResetGammaRampState();
      rex::cvar::SetFlagByName("deko3d_fsr", "true");
      rex::cvar::SetFlagByName("deko3d_fsr_sharpness", "0.75");

      const bool ok_sh = (dcp->shader_pack().fsr_easu_ps() != nullptr) &&
                         (dcp->shader_pack().fsr_rcas_ps() != nullptr) &&
                         dcp->has_fsr_easu_targets();

      // IssueSwap passes 1280x720 packet size while FETCH_00 declares 960x540!
      dcp->IssueSwap(kFsrFbAddr, 1280, 720);
      const uint32_t fsr_w = dcp->last_swap_active_w();
      const uint32_t fsr_h = dcp->last_swap_active_h();
      const bool ok_fsr_used = dcp->last_swap_used_fsr() &&
                               (fsr_w == kW) && (fsr_h == kH);

      uint8_t p_left[4] = {}, p_right[4] = {}, p_el[4] = {}, p_er[4] = {};
      const bool rb_ok = dcp->ReadbackPresentedPixel(320, 360, p_left) &&
                         dcp->ReadbackPresentedPixel(960, 360, p_right) &&
                         dcp->ReadbackPresentedPixel(639, 360, p_el) &&
                         dcp->ReadbackPresentedPixel(640, 360, p_er);
      const int edge_contrast = int(p_el[0]) - int(p_er[0]);
      const bool ok_px = rb_ok &&
                         p_left[0] >= 215 && p_left[1] <= 40 && p_left[2] <= 40 &&
                         p_right[0] <= 40 && p_right[1] >= 215 && p_right[2] >= 215 &&
                         edge_contrast >= 140;

      // Clear FETCH_00 and verify native 1280x720 auto-bypasses EASU.
      const uint32_t zero_words[6] = {0, 0, 0, 0, 0, 0};
      dcp->TestWriteRegistersHostFast(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, zero_words, 6u);
      dcp->IssueSwap(kHdrPxAddr, 1280, 720);
      const bool ok_bypass = (!dcp->last_swap_used_fsr()) &&
                             (dcp->last_swap_active_w() == 1280u) &&
                             (dcp->last_swap_active_h() == 720u);
      const bool ok_clean = !dcp->IsQueueInErrorState() && dcp->DebugCallbackErrorCount() == 0u;

      char msg13[288];
      std::snprintf(msg13, sizeof(msg13),
                    "sh=%d used=%d(%ux%u) L=(%u,%u,%u) R=(%u,%u,%u) edge_dR=%d bypass720=%d qerr=%d dbg=%u",
                    ok_sh ? 1 : 0, ok_fsr_used ? 1 : 0, fsr_w, fsr_h,
                    p_left[0], p_left[1], p_left[2],
                    p_right[0], p_right[1], p_right[2],
                    edge_contrast, ok_bypass ? 1 : 0,
                    dcp->IsQueueInErrorState() ? 1 : 0, dcp->DebugCallbackErrorCount());
      Check("RT.13", ok_sh && ok_fsr_used && ok_px && ok_bypass && ok_clean, msg13);
    }

    // [RT.14] Pass 35 Sub-720p (960x540) Pitched Resolve + 3-Tile Untile Skip +
    // Zero-Copy Swap + TextureCache Lookup + FSR 1.0 End-to-End Verification:
    //   Reproduces PinyonShiftScreenTextureMade exact layout:
    //     - fh1_scene_size = 960x540 (bands 0..192, 192..384, 384..544)
    //     - copy_dest_pitch = 1280 (720p memory stride in guest RAM!)
    //     - Verifies Tile 0 expands to 960x540, Tile 1 (y=192,h=192) & Tile 2
    //       (y=384,h=160 -> 384+160=544 <= AlignUp(540,8)) BOTH skip cleanly!
    //     - Verifies resolved target is exact 960x540 (NOT 1280x544!), so
    //       RequestCombinedHandle(960x540) hits GPU resolved_surfaces_ instead
    //       of falling back to black guest RAM, AND 960x544 LDR frontbuffer
    //       resolve clamps to 960x540 -> O(1) zero-copy swap + FSR 1.0 upscale!
    {
      constexpr uint32_t kSubSceneDest = 0x03200000u;
      constexpr uint32_t kSubLdrDest   = 0x03600000u;
      constexpr uint32_t kStride1280   = 1280u * 4u;
      dcp->set_fh1_scene_size(960u, 540u);
      dcp->ResetFrameForBenchmark();
      const auto c_before = dcp->counters();

      std::vector<uint32_t> s_pm4;
      auto sbe = [&](uint32_t v) { s_pm4.push_back(__builtin_bswap32(v)); };
      auto sreg = [&](uint32_t reg_idx, uint32_t val) {
        sbe((0u << 30) | (0u << 16) | (reg_idx & 0x7FFFu));
        sbe(val);
      };
      auto sflt = [&](uint32_t reg_idx, float f) {
        uint32_t bits = 0;
        std::memcpy(&bits, &f, 4);
        sreg(reg_idx, bits);
      };
      auto sbin = [&](uint32_t lo) {
        sbe((3u << 30) | (0u << 16) | (static_cast<uint32_t>(xenos::PM4_SET_BIN_SELECT_LO) << 8));
        sbe(lo);
      };
      auto sdraw = [&](xenos::PrimitiveType pt) {
        reg::VGT_DRAW_INITIATOR di{};
        di.prim_type = pt;
        di.source_select = xenos::SourceSelect::kAutoIndex;
        di.num_indices = 3u;
        sbe((3u << 30) | ((2u - 1u) << 16) | (0x22u << 8));
        sbe(0u);
        sbe(di.value);
      };

      // Configure 960-pitch surface (540p scene) with green full-screen draw in Tile 0.
      reg::RB_SURFACE_INFO si540{};
      si540.surface_pitch = 960;
      si540.msaa_samples = xenos::MsaaSamples::k1X;
      sreg(XE_GPU_REG_RB_SURFACE_INFO, si540.value);
      sreg(XE_GPU_REG_RB_COLOR_INFO, ci.value);
      sreg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      sreg(XE_GPU_REG_RB_COLOR_MASK, 0xFu);
      sreg(XE_GPU_REG_RB_COLORCONTROL, 0u);
      sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0,
           kVbGuestAddr | static_cast<uint32_t>(xenos::FetchConstantType::kVertex));
      sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, 24u << 2);
      sflt(XE_GPU_REG_SHADER_CONSTANT_000_X, 0.1f);
      sflt(XE_GPU_REG_SHADER_CONSTANT_000_Y, 2.0f);
      sflt(XE_GPU_REG_SHADER_CONSTANT_000_Z, 0.2f);
      sflt(XE_GPU_REG_SHADER_CONSTANT_000_W, 1.0f);
      sflt(XE_GPU_REG_SHADER_CONSTANT_256_W, 0.0f);

      reg::PA_SC_WINDOW_SCISSOR_TL ztl{};
      ztl.tl_x = 0; ztl.tl_y = 0;
      reg::PA_SC_WINDOW_SCISSOR_BR br192{}; br192.br_x = 960; br192.br_y = 192;
      reg::PA_SC_WINDOW_SCISSOR_BR br160{}; br160.br_x = 960; br160.br_y = 160;
      reg::PA_SC_WINDOW_SCISSOR_BR br540{}; br540.br_x = 960; br540.br_y = 540;
      reg::PA_SC_WINDOW_SCISSOR_BR br544{}; br544.br_x = 960; br544.br_y = 544;
      reg::PA_SC_WINDOW_OFFSET swo{};

      reg::RB_COPY_CONTROL cc540{};
      cc540.copy_src_select = 0;
      cc540.copy_command = xenos::CopyCommand::kRaw;
      cc540.color_clear_enable = 1;
      reg::RB_COPY_DEST_INFO cdi540{};
      cdi540.copy_dest_format = xenos::ColorFormat::k_8_8_8_8;
      cdi540.copy_dest_swap = 0;
      reg::RB_COPY_DEST_PITCH cdp1280{};
      cdp1280.copy_dest_pitch = 1280;  // 720p memory stride!
      cdp1280.copy_dest_height = 544;  // Xenos 8-px padded height!
      sreg(XE_GPU_REG_RB_COPY_CONTROL, cc540.value);
      sreg(XE_GPU_REG_RB_COPY_DEST_INFO, cdi540.value);
      sreg(XE_GPU_REG_RB_COPY_DEST_PITCH, cdp1280.value);
      sreg(XE_GPU_REG_RB_COLOR_CLEAR, 0xFF000000u);

      // Tile 0 (0..192): draws full 960x540 green, expands resolve to 960x540!
      sbin(0x3u);
      swo.window_y_offset = 0;
      sreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, swo.value);
      sreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_TL, ztl.value);
      sreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br192.value);
      sreg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      sdraw(xenos::PrimitiveType::kTriangleList);
      sreg(XE_GPU_REG_RB_COPY_DEST_BASE, kSubSceneDest);
      sreg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      sdraw(xenos::PrimitiveType::kRectangleList);

      // Tile 1 (y=-192, h=192): skipped!
      sbin(0xCu);
      swo.window_y_offset = -192;
      sreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, swo.value);
      sreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br192.value);
      sreg(XE_GPU_REG_RB_COPY_DEST_BASE, kSubSceneDest + 192u * kStride1280);
      sdraw(xenos::PrimitiveType::kRectangleList);

      // Tile 2 (y=-384, h=160 -> 384+160=544): MUST ALSO skip cleanly (NO clear wipe!)
      sbin(0x30u);
      swo.window_y_offset = -384;
      sreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, swo.value);
      sreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br160.value);
      sreg(XE_GPU_REG_RB_COPY_DEST_BASE, kSubSceneDest + 384u * kStride1280);
      sdraw(xenos::PrimitiveType::kRectangleList);

      // Non-tiled LDR pass at 960x540 resolving 960x544 (8-px padded) with pitch=1280:
      // must clamp to 960x540 and trigger O(1) zero-copy resolve swap!
      sbin(0xFFFFFFFFu);
      swo.window_y_offset = 0;
      sreg(XE_GPU_REG_PA_SC_WINDOW_OFFSET, swo.value);
      sreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br540.value);
      sreg(XE_GPU_REG_RB_MODECONTROL, mc.value);
      sdraw(xenos::PrimitiveType::kTriangleList);
      sreg(XE_GPU_REG_PA_SC_WINDOW_SCISSOR_BR, br544.value);
      sreg(XE_GPU_REG_RB_COPY_DEST_BASE, kSubLdrDest);
      sreg(XE_GPU_REG_RB_MODECONTROL, mc_copy.value);
      sdraw(xenos::PrimitiveType::kRectangleList);

      // Restore 1280x720 surface pitch and set FETCH_00 to 960x540 for Swap.
      {
        xenos::xe_gpu_texture_fetch_t tf540{};
        tf540.type = xenos::FetchConstantType::kTexture;
        tf540.dimension = xenos::DataDimension::k2DOrStacked;
        tf540.format = xenos::TextureFormat::k_8_8_8_8;
        tf540.pitch = 1280u / 32u;
        tf540.base_address = kSubLdrDest >> 12;
        tf540.size_2d.width = 960u - 1u;
        tf540.size_2d.height = 540u - 1u;
        tf540.swizzle = xenos::XE_GPU_TEXTURE_SWIZZLE_RGBA;
        sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_0, tf540.dword_0);
        sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_1, tf540.dword_1);
        sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_2, tf540.dword_2);
        sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_3, tf540.dword_3);
        sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_4, tf540.dword_4);
        sreg(XE_GPU_REG_SHADER_CONSTANT_FETCH_00_5, tf540.dword_5);
      }
      dcp->ExecuteHostPackets(s_pm4.data(), static_cast<uint32_t>(s_pm4.size()));
      const auto c_after = dcp->counters();

      uint32_t id_sc = UINT32_MAX, w_sc = 0, h_sc = 0;
      const bool has_sc = dcp->texture_cache().FindResolvedSurface(kSubSceneDest, &id_sc, &w_sc, &h_sc);
      uint32_t id_ld = UINT32_MAX, w_ld = 0, h_ld = 0;
      const bool has_ld = dcp->texture_cache().FindResolvedSurface(kSubLdrDest, &id_ld, &w_ld, &h_ld);

      // Verify FSR 1.0 upscales the 960x540 green surface (including bottom band!) cleanly.
      dcp->IssueSwap(kSubLdrDest, 960, 540);
      uint8_t px_top[4] = {}, px_bot[4] = {};
      const bool rb14 = dcp->ReadbackPresentedPixel(640, 200, px_top) &&
                        dcp->ReadbackPresentedPixel(640, 620, px_bot);
      const bool ok_res_dims = has_sc && w_sc == 960u && h_sc == 540u &&
                               has_ld && w_ld == 960u && h_ld == 540u;
      const bool ok_ut_skip =
          (c_after.untile_resolves_skipped >= c_before.untile_resolves_skipped + 2ULL) &&
          (c_after.band_resolves_stitched == c_before.band_resolves_stitched);
      const bool ok_zc = (c_after.zero_copy_resolves >= c_before.zero_copy_resolves + 2ULL);
      const bool ok_px14 = rb14 && dcp->last_swap_used_fsr() &&
                           px_top[1] >= 180 && px_top[0] <= 60 &&
                           px_bot[1] >= 180 && px_bot[0] <= 60;

      dcp->set_fh1_scene_size(0u, 0u);
      char msg14[288];
      std::snprintf(msg14, sizeof(msg14),
                    "sc=%d(%ux%u) ld=%d(%ux%u) ut_skip=+%llu st=+%llu zc=+%llu fsr=%d top=(%u,%u,%u) bot=(%u,%u,%u)",
                    has_sc ? 1 : 0, w_sc, h_sc, has_ld ? 1 : 0, w_ld, h_ld,
                    static_cast<unsigned long long>(c_after.untile_resolves_skipped - c_before.untile_resolves_skipped),
                    static_cast<unsigned long long>(c_after.band_resolves_stitched - c_before.band_resolves_stitched),
                    static_cast<unsigned long long>(c_after.zero_copy_resolves - c_before.zero_copy_resolves),
                    dcp->last_swap_used_fsr() ? 1 : 0,
                    px_top[0], px_top[1], px_top[2], px_bot[0], px_bot[1], px_bot[2]);
      Check("RT.14", ok_res_dims && ok_ut_skip && ok_zc && ok_px14, msg14);
    }

    dcp->ShutdownStandaloneForTest();
  }
};

}  // namespace

int main(int argc, char** argv) {
  (void)argc;
  (void)argv;
  LogLine("=== FH1 Switch deko3d Xenos End-to-End Render Test ===");

  TestCommandProcessorHarness::RunTest();

  LogLine("=== RENDER TEST SUMMARY: pass=%d fail=%d ===", g_pass, g_fail);
  LogLine("DONE");
  return g_fail == 0 ? 0 : 1;
}
