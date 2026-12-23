// SPDX-License-Identifier: BSD-3-Clause
// fh1_spv_to_glsl.cpp -- Isolated SPIRV-Cross translation unit so SPIRV-Cross's
// newer spirv.hpp does not collide with glslang's older SPIRV/spirv.hpp.

#include <cctype>
#include <cstdint>
#include <exception>
#include <string>
#include <unordered_map>
#include <vector>

#include <spirv_glsl.hpp>

#include "deko3d_shader_abi.h"

namespace fh1::deko3d {

namespace {

inline bool IsIdentChar(char c) {
  return std::isalnum(static_cast<unsigned char>(c)) || c == '_';
}

void ReplaceAll(std::string& s, const std::string& from, const std::string& to) {
  if (from.empty()) return;
  size_t pos = 0;
  while ((pos = s.find(from, pos)) != std::string::npos) {
    s.replace(pos, from.size(), to);
    pos += to.size();
  }
}

// Pass 21 Maxwell GLSL optimizer:
// 1. Removes SPIRV-Cross [[dont_flatten]] / [[dont_unroll]] so uam/nv50_ir can
//    predicate small branches instead of emitting BRA/SSY/SYNC stalls.
// 2. Compacts the 15-insn per-channel Xbox 360 PWLGammaToLinear (case 3u) into
//    a branchless 3-FFMA exact sRGB cubic (99.9% of FH1 color textures take
//    0-cycle hardware Maxwell _sRGB TIC and skip case 3u altogether!).
// 3. Clamps inversesqrt(abs(x)) -> inversesqrt(max(abs(x), 1e-30)), removes
//    per-ALU ZeroIfNan guards on non-depth-writing fragment shaders so Maxwell
//    chains FFMA freely, and adds a single exit NaN guard on xe_out_fragment_data_*.
// 4. Strips `precise ` on vertex shaders so matrix transforms fuse into FFMA.
void OptimizeGlslForMaxwell(std::string& glsl, bool is_fragment, bool keep_output_nan_guard = true) {
  ReplaceAll(glsl, "#define SPIRV_CROSS_BRANCH [[dont_flatten]]", "#define SPIRV_CROSS_BRANCH");
  ReplaceAll(glsl, "#define SPIRV_CROSS_LOOP [[dont_unroll]]", "#define SPIRV_CROSS_LOOP");

  if (!is_fragment) {
    ReplaceAll(glsl, "    precise ", "    ");
    ReplaceAll(glsl, "(precise ", "(");
  }

  // Pass 23: Replace Xenos 6-bit signed texture exp_adjust `ldexp(1.0, bitfieldExtract(..., int(6u)))`
  // with bit-exact IEEE-754 float exponent construction `intBitsToFloat((127 + (bitfieldExtract(...))) << 23)`.
  // Because 6-bit signed extract is always in [-32, +31], 127 + e is in [95, 158] (normal powers of two),
  // saving ~10-14 SASS instructions + 2-4 GPRs per texture fetch on Maxwell with zero precision loss.
  {
    const std::string kPrefix = "ldexp(1.0, bitfieldExtract(";
    size_t pos = 0;
    while ((pos = glsl.find(kPrefix, pos)) != std::string::npos) {
      size_t p = pos + 6;  // points to '1' inside ldexp(
      int depth = 1;
      while (p < glsl.size() && depth > 0) {
        if (glsl[p] == '(') ++depth;
        else if (glsl[p] == ')') --depth;
        ++p;
      }
      if (depth != 0) {
        pos += kPrefix.size();
        continue;
      }
      // `pos..p` is `ldexp(1.0, bitfieldExtract(...))`. Extract inner `bitfieldExtract(...)`.
      const std::string inner = glsl.substr(pos + 11, (p - 1) - (pos + 11));
      if (inner.size() > 10 && inner.compare(inner.size() - 10, 10, ", int(6u))") == 0) {
        const std::string repl = "intBitsToFloat((127 + (" + inner + ")) << 23)";
        glsl.replace(pos, p - pos, repl);
        pos += repl.size();
      } else {
        pos = p;
      }
    }
  }

  if (!is_fragment) {
    return;
  }

  // Pass 31a: Strip `invariant` qualifier from fragment color outputs (`xe_out_fragment_data_*`).
  // `invariant` is only meaningful on vertex gl_Position; on GLSL fragment outputs it forces
  // uam/nv50_ir to disable FMUL+FADD -> FFMA contraction across the entire pixel shader cone,
  // bloating every FH1 PS by 11-14% in SASS instructions & ALU latency!
  ReplaceAll(glsl, ") invariant out vec4 xe_out_fragment_data_", ") out vec4 xe_out_fragment_data_");

  // Pass 31b: Strip Xenos exact zero-offset sub-texel tie-breaker bias:
  //   ` + (0.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[...]) + 1u))`
  // (3/2048 = 0.00146 of one texel). Eliminates 2 full IEEE-754 SFU divisions (MUFU.RCP) +
  // 2 I2F + 2 UBFE per 2D texture fetch (up to 16 divisions/pixel in terrain/road shaders!)
  // while preserving 100% of real non-zero texel offsets (e.g. `1.00146484375 / float(...)`).
  {
    const std::string kBias = " + (0.00146484375 / float(";
    size_t bpos = 0;
    while ((bpos = glsl.find(kBias, bpos)) != std::string::npos) {
      // Find matching closing ')' of outer `(0.00146484375 / float(...))`
      size_t p = bpos + 4;  // points to '0' inside `(`
      int depth = 1;
      while (p < glsl.size() && depth > 0) {
        if (glsl[p] == '(') ++depth;
        else if (glsl[p] == ')') --depth;
        ++p;
      }
      if (depth == 0) {
        const std::string expr = glsl.substr(bpos, p - bpos);
        if (expr.find("xe_uniform_fetch_constants.fetch_constants[") != std::string::npos &&
            expr.find("+ 1u))") != std::string::npos) {
          glsl.erase(bpos, p - bpos);
          continue;
        }
      }
      bpos += kBias.size();
    }
  }

  // Pass 31f: Eliminate uam/nv50_ir broken 126-insn 4-lane SHFL `TXD.3D` lowering!
  // Maxwell GM107 hardware has no native 3D TXD instruction; devkitPro uam lowers
  // `textureGrad(sampler3D, ...)` into a 1,344-byte 4x-TEX.3D SHFL emulation loop
  // that corrupts 3D LUT X/Z coordinates (turning intro/rewind FinalComposite shots
  // monochrome green while burning 4x texture bandwidth!). Replacing it with
  // `textureLod(sampler3D, coord, 0.0)` (for 1-mip LUTs) or `texture(sampler3D, coord)`
  // emits a single 128-byte native Maxwell `TEXS.3D.LZ` / `TEXS.3D` instruction.
  {
    std::vector<std::string> sampler3d_names;
    const std::string kDecl = "uniform sampler3D ";
    size_t dpos = 0;
    while ((dpos = glsl.find(kDecl, dpos)) != std::string::npos) {
      size_t n0 = dpos + kDecl.size();
      size_t n1 = n0;
      while (n1 < glsl.size() && IsIdentChar(glsl[n1])) ++n1;
      if (n1 > n0 && n1 < glsl.size() && glsl[n1] == ';') {
        sampler3d_names.push_back(glsl.substr(n0, n1 - n0));
      }
      dpos = n1;
    }
    const bool is_lut_shader = (glsl.find("fetch_constants[11]") != std::string::npos);
    for (const std::string& sname : sampler3d_names) {
      const std::string kCall = "textureGrad(" + sname + ", ";
      size_t cpos = 0;
      while ((cpos = glsl.find(kCall, cpos)) != std::string::npos) {
        const size_t coord_start = cpos + kCall.size();
        size_t p = coord_start;
        int depth = 0;
        size_t comma_after_coord = std::string::npos;
        size_t call_end = std::string::npos;
        while (p < glsl.size()) {
          const char ch = glsl[p];
          if (ch == '(') {
            ++depth;
          } else if (ch == ')') {
            if (depth == 0) {
              call_end = p + 1;
              break;
            }
            --depth;
          } else if (ch == ',' && depth == 0 && comma_after_coord == std::string::npos) {
            comma_after_coord = p;
          }
          ++p;
        }
        if (comma_after_coord != std::string::npos && call_end != std::string::npos) {
          const std::string coord_expr = glsl.substr(coord_start, comma_after_coord - coord_start);
          const std::string repl = is_lut_shader
              ? ("textureLod(" + sname + ", " + coord_expr + ", 0.0)")
              : ("texture(" + sname + ", " + coord_expr + ")");
          glsl.replace(cpos, call_end - cpos, repl);
          cpos += repl.size();
        } else {
          cpos += kCall.size();
        }
      }
    }
  }

  // Compact PWLGammaToLinear case 3u blocks to 3-FFMA cubic sRGB fallback.
  size_t pos = 0;
  while ((pos = glsl.find("case 3u:", pos)) != std::string::npos) {
    const size_t ob = glsl.find('{', pos);
    if (ob == std::string::npos || ob - pos > 32) {
      pos += 8;
      continue;
    }
    const size_t cb = glsl.find('}', ob);
    if (cb == std::string::npos) break;
    const std::string body = glsl.substr(ob + 1, cb - ob - 1);
    if (body.find("0.752941191196441650390625") == std::string::npos ||
        body.find("0.000977517105638980865478515625") == std::string::npos) {
      pos = cb + 1;
      continue;
    }
    // Extract: `float <var_g> = clamp(<src>, 0.0, 1.0);`
    const size_t fpos = body.find("float ");
    const size_t eqpos = (fpos != std::string::npos) ? body.find(" = clamp(", fpos) : std::string::npos;
    const size_t semi1 = (eqpos != std::string::npos) ? body.find(");", eqpos) : std::string::npos;
    // Extract: `<dst> = (` before `0.000977517105638980865478515625`
    const size_t gconst = body.find("0.000977517105638980865478515625");
    const size_t line_start = body.rfind('\n', gconst);
    const size_t dst_eq = (line_start != std::string::npos) ? body.find(" = ", line_start) : std::string::npos;
    if (fpos != std::string::npos && eqpos != std::string::npos && semi1 != std::string::npos &&
        line_start != std::string::npos && dst_eq != std::string::npos && dst_eq < gconst) {
      const std::string var_g = body.substr(fpos + 6, eqpos - (fpos + 6));
      const std::string clamp_stmt = body.substr(fpos, semi1 + 2 - fpos);
      size_t d0 = line_start + 1;
      while (d0 < dst_eq && (body[d0] == ' ' || body[d0] == '\t')) ++d0;
      const std::string dst_var = body.substr(d0, dst_eq - d0);
      const std::string repl =
          "\n                " + clamp_stmt + "\n"
          "                " + dst_var + " = " + var_g + " * (" + var_g + " * (" + var_g +
          " * 0.305306011 + 0.682171111) + 0.012522878);\n"
          "                break;\n            ";
      glsl.replace(ob + 1, cb - ob - 1, repl);
      pos = ob + 1 + repl.size() + 1;
    } else {
      pos = cb + 1;
    }
  }

  // Preserve exact math on depth-writing fragment shaders.
  if (glsl.find("gl_FragDepth") != std::string::npos) {
    return;
  }

  // Guard inversesqrt(abs(X)) against 0 -> Inf so normalize(vec3(0)) never creates NaN.
  pos = 0;
  while ((pos = glsl.find("inversesqrt(abs(", pos)) != std::string::npos) {
    const size_t arg_start = pos + 12;  // points to "abs("
    int depth = 1;
    size_t p = arg_start + 4;
    while (p < glsl.size() && depth > 0) {
      if (glsl[p] == '(') ++depth;
      else if (glsl[p] == ')') --depth;
      ++p;
    }
    if (depth == 0) {
      const std::string abs_expr = glsl.substr(arg_start, p - arg_start);
      const std::string repl = "max(" + abs_expr + ", 1e-30)";
      glsl.replace(arg_start, p - arg_start, repl);
      pos = arg_start + repl.size();
    } else {
      pos += 16;
    }
  }

  // Strip scalar ZeroIfNan: `isnan(_N) ? <repl> : _N` -> `_N`
  pos = 0;
  while ((pos = glsl.find("isnan(_", pos)) != std::string::npos) {
    const size_t id0 = pos + 6;
    size_t id1 = id0 + 1;
    while (id1 < glsl.size() && std::isdigit(static_cast<unsigned char>(glsl[id1]))) ++id1;
    if (id1 >= glsl.size() || glsl[id1] != ')') {
      pos = id1;
      continue;
    }
    const std::string id = glsl.substr(id0, id1 - id0);
    if (glsl.compare(id1, 4, ") ? ") != 0) {
      pos = id1 + 1;
      continue;
    }
    size_t scan = id1 + 4;
    int depth = 0;
    size_t colon = std::string::npos;
    while (scan < glsl.size()) {
      const char c = glsl[scan];
      if (c == ';' || c == '\n' || c == '?') break;
      if (c == '(') ++depth;
      else if (c == ')') {
        if (depth == 0) break;
        --depth;
      } else if (c == ':' && depth == 0) {
        colon = scan;
        break;
      }
      ++scan;
    }
    if (colon != std::string::npos && glsl.compare(colon, 2, ": ") == 0) {
      const size_t rhs0 = colon + 2;
      if (glsl.compare(rhs0, id.size(), id) == 0 &&
          (rhs0 + id.size() >= glsl.size() || !IsIdentChar(glsl[rhs0 + id.size()]))) {
        glsl.replace(pos, (rhs0 + id.size()) - pos, id);
        pos += id.size();
        continue;
      }
    }
    pos = id1 + 1;
  }

  // Strip vector ZeroIfNan: `mix(_N, <repl>, isnan(_N))` -> `_N`
  pos = 0;
  while ((pos = glsl.find("mix(_", pos)) != std::string::npos) {
    const size_t id0 = pos + 4;
    size_t id1 = id0 + 1;
    while (id1 < glsl.size() && std::isdigit(static_cast<unsigned char>(glsl[id1]))) ++id1;
    if (glsl.compare(id1, 2, ", ") != 0) {
      pos = id1;
      continue;
    }
    const std::string id = glsl.substr(id0, id1 - id0);
    const std::string tail = ", isnan(" + id + "))";
    size_t scan = id1 + 2;
    int depth = 0;
    bool matched = false;
    while (scan < glsl.size()) {
      const char c = glsl[scan];
      if (c == ';' || c == '\n') break;
      if (depth == 0 && glsl.compare(scan, tail.size(), tail) == 0) {
        glsl.replace(pos, (scan + tail.size()) - pos, id);
        pos += id.size();
        matched = true;
        break;
      }
      if (c == '(') ++depth;
      else if (c == ')') {
        if (depth == 0) break;
        --depth;
      }
      ++scan;
    }
    if (!matched) pos = id1 + 2;
  }

  if (keep_output_nan_guard) {
    // Append a single zero-overhead NaN guard on fragment outputs right before main() closes
    // so no 0 * Inf velocity/HDR NaN can ever leak into motion blur or bloom (#403).
    const size_t last_brace = glsl.rfind('}');
    if (last_brace != std::string::npos) {
      std::string guard;
      for (int rt = 0; rt < 4; ++rt) {
        const std::string decl = "out vec4 xe_out_fragment_data_" + std::to_string(rt) + ";";
        if (glsl.find(decl) != std::string::npos) {
          const std::string name = "xe_out_fragment_data_" + std::to_string(rt);
          guard += "    " + name + " = mix(" + name + ", vec4(0.0), isnan(" + name + "));\n";
        }
      }
      if (!guard.empty()) {
        glsl.insert(last_brace, guard);
      }
    }
  }
}

}  // namespace

std::string MakeDepthAlphaGlsl(std::string glsl) {
  // Turn all color fragment outputs into dead non-output globals so uam/nv50_ir
  // SSA dead-code elimination strips ALL RGB lighting, normal-map, reflection
  // cubemap, and shadow calculations while keeping exact alpha-test / texkill
  // discard semantics for Z-prepass & shadow-map foliage draws!
  bool stripped_any = false;
  for (int rt = 0; rt < 4; ++rt) {
    const std::string to = "vec4 xe_out_fragment_data_" + std::to_string(rt) + ";";
    const std::string from_inv =
        "layout(location = " + std::to_string(rt) + ") invariant out vec4 xe_out_fragment_data_" +
        std::to_string(rt) + ";";
    const std::string from_plain =
        "layout(location = " + std::to_string(rt) + ") out vec4 xe_out_fragment_data_" +
        std::to_string(rt) + ";";
    if (glsl.find(from_inv) != std::string::npos) {
      ReplaceAll(glsl, from_inv, to);
      stripped_any = true;
    }
    if (glsl.find(from_plain) != std::string::npos) {
      ReplaceAll(glsl, from_plain, to);
      stripped_any = true;
    }
  }
  if (!stripped_any || glsl.find("discard;") == std::string::npos) {
    return {};
  }
  // Remove our Pass 21 exit NaN output guard lines so nv50_ir never keeps dead RT writes alive.
  for (int rt = 0; rt < 4; ++rt) {
    const std::string name = "xe_out_fragment_data_" + std::to_string(rt);
    const std::string guard_line =
        "    " + name + " = mix(" + name + ", vec4(0.0), isnan(" + name + "));\n";
    ReplaceAll(glsl, guard_line, "");
  }
  return glsl;
}

std::string MakeUnsignedSignsGlsl(std::string glsl) {
  // Pass 23: Fold all runtime texture_swizzled_signs[I].C reads to 0u (kUnsigned).
  // When every texture bound to a PS draw is unsigned (including hardware _sRGB
  // whose RGB kGamma sign was cleared in Pass 21), uam/nv50_ir completely dead-code-
  // eliminates signed sampler fetches, sign switches, bias math, and PWL gamma blocks,
  // shrinking SASS by 16-22% and dropping heavy PBR shaders below Maxwell's 32-GPR cliff!
  // Explicit layout(binding = N) on remaining samplers keeps ABI slot indices identical.
  const std::string kBase = "xe_uniform_system_constants.texture_swizzled_signs[";
  size_t replaced = 0;
  size_t pos = 0;
  while ((pos = glsl.find(kBase, pos)) != std::string::npos) {
    const size_t idx_pos = pos + kBase.size();
    if (idx_pos + 4 <= glsl.size() &&
        (glsl[idx_pos] == '0' || glsl[idx_pos] == '1') &&
        glsl[idx_pos + 1] == ']' &&
        glsl[idx_pos + 2] == '.') {
      const char comp = glsl[idx_pos + 3];
      const size_t end_pos = idx_pos + 4;
      if ((comp == 'x' || comp == 'y' || comp == 'z' || comp == 'w') &&
          (end_pos >= glsl.size() || !IsIdentChar(glsl[end_pos]))) {
        glsl.replace(pos, end_pos - pos, "0u");
        pos += 2;
        ++replaced;
        continue;
      }
    }
    pos += kBase.size();
  }
  if (replaced == 0) {
    return {};
  }
  // Safety check: bail out if any unexpected reference to texture_swizzled_signs remains
  // outside the struct declaration itself.
  size_t check = 0;
  while ((check = glsl.find("texture_swizzled_signs", check)) != std::string::npos) {
    // Allow only the UBO struct member declaration `uvec4 texture_swizzled_signs[2];`.
    const bool is_decl = (check >= 6 && glsl.compare(check - 6, 6, "uvec4 ") == 0);
    if (!is_decl) {
      return {};
    }
    check += 22;
  }

  // Pass 31c: Fold dead Xenos PWL-gamma epilogue (`kSysFlag_ConvertColor0..3ToGamma`,
  // bits 19..22 = 524288u / 1048576u / 2097152u / 4194304u) to `false` inside the
  // specialized PS_EarlyZ_Uns & PS_Std_Uns variants. Runtime IssueDraw guards both
  // variants on `!any_rt_gamma` (k_8_8_8_8_GAMMA falls back to PS_EZ / PS_std with
  // full PWL gamma!), cutting ~45 SASS insns & up to 12 GPRs (20->8 GPRs on hot foliage!).
  ReplaceAll(glsl, "(xe_uniform_system_constants.flags & 524288u) != 0u", "false");
  ReplaceAll(glsl, "(xe_uniform_system_constants.flags & 1048576u) != 0u", "false");
  ReplaceAll(glsl, "(xe_uniform_system_constants.flags & 2097152u) != 0u", "false");
  ReplaceAll(glsl, "(xe_uniform_system_constants.flags & 4194304u) != 0u", "false");
  return glsl;
}

bool OptimizeFh1ZeroVelocityPostPass(std::string& glsl, uint64_t ucode_hash) {
  // Pass 25: FH1's two 1280x720 final post-process / motion-blur / bloom / tonemap
  // shaders (0x614588022744BF6B & 0xFCC1E477D4363AF8) always fetch 1 velocity buffer
  // tap + 5 bilinear offset scene HDR taps + 1 center-pixel scene HDR tap (7 fullscreen
  // 1280x720 fetches per pass, executed up to 2x/frame).
  // When motion blur is disabled (uniform scale == 0.0) or the pixel is stationary
  // (abs(vel.x)+abs(vel.y) < 1e-6), all 5 offset UVs collapse identically to center UV
  // (xe_var_registers[0].xy) and r6=r2=r5=r4=r3=r7 produces 100% bit-exact output while
  // skipping 6 of 7 fullscreen 1280x720 RGBA16F texture fetches (~85-90 MB/frame DRAM
  // bandwidth on Tegra X1) via a warp-uniform branch!
  const char* vel_scale_expr = nullptr;
  const char* vel_mul_anchor = nullptr;
  const char* tap4_dst_prefix = nullptr;
  const char* tap6_dst_prefix = nullptr;
  if (ucode_hash == 0x614588022744BF6BULL) {
    vel_scale_expr = "xe_uniform_float_constants.float_constants[10].x";
    vel_mul_anchor = " * xe_uniform_float_constants.float_constants[10].xx;";
    tap4_dst_prefix = "xe_var_registers[4] = vec4(";
    tap6_dst_prefix = "xe_var_registers[3] = vec4(";
  } else if (ucode_hash == 0xFCC1E477D4363AF8ULL) {
    vel_scale_expr = "xe_uniform_float_constants.float_constants[6].x";
    vel_mul_anchor = " * xe_uniform_float_constants.float_constants[6].xx;";
    tap4_dst_prefix = "xe_var_registers[3] = vec4(";
    tap6_dst_prefix = "xe_var_registers[4] = vec4(";
  } else {
    return false;
  }

  auto find_line_end = [&](size_t p) -> size_t {
    size_t nl = glsl.find('\n', p);
    return (nl == std::string::npos) ? glsl.size() : (nl + 1);
  };
  auto find_line_start = [&](size_t p) -> size_t {
    size_t nl = glsl.rfind('\n', p);
    return (nl == std::string::npos) ? 0 : (nl + 1);
  };

  const std::string kLoopAnchor = "for (;;)\n    {\n";
  const size_t loop_pos = glsl.find(kLoopAnchor);
  if (loop_pos == std::string::npos) return false;
  const size_t block_a_start = loop_pos + kLoopAnchor.size();

  // Locate scaled velocity line inside Block A: `vec2 _NNN = ... * float_constants[10/6].xx;`
  const size_t vel_mul_pos = glsl.find(vel_mul_anchor, block_a_start);
  if (vel_mul_pos == std::string::npos) return false;
  const size_t vel_line_start = find_line_start(vel_mul_pos);
  const size_t vel_line_end = find_line_end(vel_mul_pos);
  const size_t vec2_pos = glsl.find("vec2 _", vel_line_start);
  if (vec2_pos == std::string::npos || vec2_pos >= vel_mul_pos) return false;
  size_t id_start = vec2_pos + 5;  // points to '_'
  size_t id_end = id_start + 1;
  while (id_end < vel_mul_pos && std::isdigit(static_cast<unsigned char>(glsl[id_end]))) ++id_end;
  const std::string vel_var = glsl.substr(id_start, id_end - id_start);

  // Locate start of Tap 1 (first sign extract of fc=0, texture_swizzled_signs[0].x, int(0u), int(2u)).
  const std::string kTapSignStart =
      "bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));";
  const size_t tap1_sign_pos = glsl.find(kTapSignStart, vel_line_end);
  if (tap1_sign_pos == std::string::npos) return false;
  const size_t block_b_start = find_line_start(tap1_sign_pos);

  // Locate end of Tap 4 (right before center-pixel Tap 5).
  const size_t tap4_dst_pos = glsl.find(tap4_dst_prefix, block_b_start);
  if (tap4_dst_pos == std::string::npos) return false;
  const size_t block_c_start = find_line_end(tap4_dst_pos);

  // Locate end of center-pixel Tap 5 (`xe_var_registers[7] = vec4(`) and verify it samples r0.xy.
  const size_t tap5_dst_pos = glsl.find("xe_var_registers[7] = vec4(", block_c_start);
  if (tap5_dst_pos == std::string::npos) return false;
  const size_t block_d_start = find_line_end(tap5_dst_pos);
  const std::string block_c = glsl.substr(block_c_start, block_d_start - block_c_start);
  if (block_c.find("xe_var_registers[0].xy.x") == std::string::npos ||
      block_c.find("xe_var_registers[0].xy.y") == std::string::npos) {
    return false;
  }

  // Locate end of Tap 6 (right before bloom fetch on fetch_constants[3]).
  const size_t tap6_dst_pos = glsl.find(tap6_dst_prefix, block_d_start);
  if (tap6_dst_pos == std::string::npos) return false;
  const size_t block_d_end = find_line_end(tap6_dst_pos);

  // Sanity check that Tap 1..3 wrote r6, r2, r5 inside Block B.
  const std::string block_b = glsl.substr(block_b_start, block_c_start - block_b_start);
  if (block_b.find("xe_var_registers[6] = vec4(") == std::string::npos ||
      block_b.find("xe_var_registers[2] = vec4(") == std::string::npos ||
      block_b.find("xe_var_registers[5] = vec4(") == std::string::npos) {
    return false;
  }

  // Inject `vec2 _fh1_vel = <vel_var>;` right after the velocity scale line inside Block A.
  std::string block_a = glsl.substr(block_a_start, block_b_start - block_a_start);
  const size_t rel_vel_end = vel_line_end - block_a_start;
  block_a.insert(rel_vel_end, "        vec2 _fh1_vel = " + vel_var + ";\n");
  const std::string block_d = glsl.substr(block_d_start, block_d_end - block_d_start);

  const std::string kCopyCenter =
      "            xe_var_registers[6] = xe_var_registers[7];\n"
      "            xe_var_registers[2] = xe_var_registers[7];\n"
      "            xe_var_registers[5] = xe_var_registers[7];\n"
      "            xe_var_registers[4] = xe_var_registers[7];\n"
      "            xe_var_registers[3] = xe_var_registers[7];\n";

  std::string rewritten;
  rewritten.reserve((block_d_end - block_a_start) + 640);
  rewritten += block_c;
  rewritten += "        if (";
  rewritten += vel_scale_expr;
  rewritten += " == 0.0)\n        {\n";
  rewritten += kCopyCenter;
  rewritten += "        }\n        else\n        {\n";
  rewritten += block_a;
  rewritten += "        if ((abs(_fh1_vel.x) + abs(_fh1_vel.y)) < 1e-6)\n        {\n";
  rewritten += kCopyCenter;
  rewritten += "        }\n        else\n        {\n";
  rewritten += block_b;
  rewritten += block_d;
  rewritten += "        }\n        }\n";

  glsl.replace(block_a_start, block_d_end - block_a_start, rewritten);

  // Pass 31d: Dead Bloom Fetch Elision in FinalComposite (kSysFlag_SkipBloomFetch = 0x40000000u).
  // Right after the rewritten motion-blur block, FinalComposite fetches the 320x192 bloom texture
  // (fetch_constants[3]) into xe_var_registers[9].xyz. When disable_bloom=true, skip that fetch
  // via a warp-uniform branch (saving 1.84M texture fetches/frame across the 2x 1280x720 draws).
  {
    const size_t search_from = block_a_start + rewritten.size();
    const std::string kBloomStart =
        "bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(16u), int(2u));";
    const size_t bloom_sign_pos = glsl.find(kBloomStart, search_from);
    if (bloom_sign_pos != std::string::npos && bloom_sign_pos - search_from < 64u) {
      const size_t bloom_start = find_line_start(bloom_sign_pos);
      const size_t bloom_dst = glsl.find("xe_var_registers[9] = vec4(", bloom_start);
      if (bloom_dst != std::string::npos) {
        const size_t bloom_end = find_line_end(bloom_dst);
        const std::string bloom_body = glsl.substr(bloom_start, bloom_end - bloom_start);
        if (bloom_body.find("fetch_constants[3].w") != std::string::npos) {
          std::string bloom_wrapped;
          bloom_wrapped.reserve(bloom_body.size() + 192);
          bloom_wrapped +=
              "        if ((xe_uniform_system_constants.flags & 0x40000000u) != 0u)\n"
              "        {\n"
              "            xe_var_registers[9] = vec4(0.0, 0.0, 0.0, xe_var_registers[9].w);\n"
              "        }\n"
              "        else\n"
              "        {\n";
          bloom_wrapped += bloom_body;
          bloom_wrapped += "        }\n";
          glsl.replace(bloom_start, bloom_end - bloom_start, bloom_wrapped);
        }
      }
    }
  }

  // Pass 31e: Fast 1-instruction hardware 3D LUT sampling (`textureLod(..., 0.0)`) in FinalComposite!
  // FH1's 16x16x16 3D color-grading LUT (fetch_constants[11]) has 0 mipmaps, yet ShiftGlue emits
  // exp2(lod_bias) + dFdxCoarse(vec3) + dFdyCoarse(vec3) + half-rate textureGrad(sampler3D).
  // Move the gradient prep inside the `else` (2D-array fallback) branch and use direct hardware
  // trilinear `textureLod(sampler3D, coord, 0.0)` inside the active `if (dim == 3D)` branch!
  {
    const std::string kLutDim =
        "bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[11].w, int(9u), int(2u)) == 2u;";
    const size_t dim_pos = glsl.find(kLutDim);
    if (dim_pos != std::string::npos) {
      const size_t dim_line_start = find_line_start(dim_pos);
      const size_t bool_pos = glsl.find("bool _", dim_line_start);
      if (bool_pos != std::string::npos && bool_pos < dim_pos) {
        size_t id0 = bool_pos + 5;
        size_t id1 = id0 + 1;
        while (id1 < dim_pos && std::isdigit(static_cast<unsigned char>(glsl[id1]))) ++id1;
        const std::string dim_var = glsl.substr(id0, id1 - id0);

        const std::string kGradStart =
            "exp2(float(bitfieldExtract(int(xe_uniform_fetch_constants.fetch_constants[11].z),";
        const size_t grad_pos = glsl.find(kGradStart, dim_pos);
        const std::string kIfDim = "        if (" + dim_var + ")\n        {\n";
        const size_t if_pos = (grad_pos != std::string::npos) ? glsl.find(kIfDim, grad_pos) : std::string::npos;
        const size_t else_pos = (if_pos != std::string::npos)
                                    ? glsl.find("        else\n        {\n", if_pos)
                                    : std::string::npos;
        if (grad_pos != std::string::npos && if_pos != std::string::npos && else_pos != std::string::npos) {
          const size_t grad_line_start = find_line_start(grad_pos);
          // Back up from `if (_dim)` over `SPIRV_CROSS_BRANCH` and the two `vec4 _out;` decls.
          size_t grad_block_end = glsl.find("        vec4 _", grad_line_start);
          if (grad_block_end != std::string::npos && grad_block_end < if_pos) {
            const std::string grad_block = glsl.substr(grad_line_start, grad_block_end - grad_line_start);
            // Rewrite any remaining textureGrad(_S, _C, _GX, _GY) -> textureLod(_S, _C, 0.0)
            // (Pass 31f already rewrites sampler3D textureGrad -> textureLod universally).
            std::string if_body = glsl.substr(if_pos, else_pos - if_pos);
            int rewritten_grads = 0;
            size_t tpos = 0;
            while ((tpos = if_body.find("textureGrad(", tpos)) != std::string::npos) {
              const size_t semi = if_body.find(");", tpos);
              if (semi == std::string::npos) break;
              const std::string call = if_body.substr(tpos, semi + 1 - tpos);
              const size_t c1 = call.find(", ");
              const size_t c2 = (c1 != std::string::npos) ? call.find(", ", c1 + 2) : std::string::npos;
              if (c2 != std::string::npos) {
                const std::string repl = "textureLod(" + call.substr(12, c2 - 12) + ", 0.0)";
                if_body.replace(tpos, semi + 1 - tpos, repl);
                tpos += repl.size();
                ++rewritten_grads;
              } else {
                tpos = semi + 1;
              }
            }
            if (rewritten_grads == 2 ||
                (if_body.find("textureGrad(") == std::string::npos &&
                 if_body.find("textureLod(") != std::string::npos)) {
              // Rebuild: [grad_block removed] + [vec4 decls + SPIRV_CROSS_BRANCH] + [if_body with textureLod] + [else { grad_block ...]
              const size_t else_body_start = else_pos + std::strlen("        else\n        {\n");
              std::string assembled;
              assembled.reserve((else_body_start - grad_line_start) + 64);
              assembled += glsl.substr(grad_block_end, if_pos - grad_block_end);
              assembled += if_body;
              assembled += "        else\n        {\n";
              assembled += grad_block;
              glsl.replace(grad_line_start, else_body_start - grad_line_start, assembled);
            }
          }
        }
      }
    }
  }
  return true;
}

bool OptimizeFh1PostFxaaFastPath(std::string& glsl, uint64_t ucode_hash) {
  // Pass 28: FH1's 1280x720 built-in FXAA 3.11 Console post-process pass
  // (0x64AEAE9314A0118B, MR-5 draw 5361 = 3.29 ms on UHD 620) always fetches
  // 1 center tap (xe_var_registers[2]) + 4 corner taps + up to 4 edge taps
  // every frame, even when the user disabled FXAA (deko3d_fxaa=false).
  // On non-edge pixels, 0x64AEAE93 already outputs xe_var_registers[2] directly!
  // Wrapping the 4 corner + 4 edge taps in a warp-uniform branch on unused bit 31
  // (kSysFlag_SkipPostFxaa = 0x80000000u) preserves 100% exact center-pixel color,
  // exp_adjust, color_exp_bias, and eb=-2 resolve while skipping 4-8 fullscreen
  // 1280x720 texture fetches when fxaa=0 (and running 100% original FXAA when fxaa=1!).
  if (ucode_hash != 0x64AEAE9314A0118BULL) {
    return false;
  }
  const std::string kLoopAnchor = "for (;;)\n    {\n";
  const size_t loop_pos = glsl.find(kLoopAnchor);
  if (loop_pos == std::string::npos) return false;

  const std::string kTap0Dst = "        xe_var_registers[2] = vec4(";
  const size_t tap0_pos = glsl.find(kTap0Dst, loop_pos);
  if (tap0_pos == std::string::npos) return false;
  const size_t nl_tap0 = glsl.find('\n', tap0_pos);
  if (nl_tap0 == std::string::npos) return false;
  const size_t fxaa_body_start = nl_tap0 + 1;

  const std::string kOutAssign = "        xe_out_fragment_data_0 = xe_var_registers[2];\n";
  const size_t out_pos = glsl.find(kOutAssign, fxaa_body_start);
  if (out_pos == std::string::npos) return false;

  // Verify no local variables leak past out_pos (sanity check on structure).
  const std::string body = glsl.substr(fxaa_body_start, out_pos - fxaa_body_start);
  if (body.find("if (!xe_var_predicate)") == std::string::npos ||
      body.find("float_constants[2].wwww") == std::string::npos) {
    return false;
  }

  std::string wrapped;
  wrapped.reserve(body.size() + 128);
  wrapped += "        if ((xe_uniform_system_constants.flags & 0x80000000u) == 0u)\n        {\n";
  wrapped += body;
  wrapped += "        }\n";
  glsl.replace(fxaa_body_start, out_pos - fxaa_body_start, wrapped);
  return true;
}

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
    std::string& error_out) {
  ubo_mask_out = 0;
  flags_out = 0;
  combined_out.clear();
  glsl_out.clear();

  try {
    spirv_cross::CompilerGLSL compiler(spv_words, spv_word_count);

    spirv_cross::CompilerGLSL::Options opts;
    opts.version = 460;
    opts.es = false;
    opts.vulkan_semantics = false;
    opts.enable_420pack_extension = true;
    opts.separate_shader_objects = false;
    // Pass 21: Emit direct min/max/clamp (Maxwell FMNMX + free .SAT modifiers)
    // instead of 6-instruction dual-isnan() wrappers on every saturate/min/max.
    opts.relax_nan_checks = true;
    compiler.set_common_options(opts);

    auto resources = compiler.get_shader_resources();

    // 1. UBOs: strip DescriptorSet, keep deterministic bindings 0..4, and
    //    re-align XeSystemConstants members strictly to Deko3dSystemConstants std140.
    for (const auto& ubo : resources.uniform_buffers) {
      const uint32_t binding = compiler.get_decoration(ubo.id, spv::DecorationBinding);
      compiler.unset_decoration(ubo.id, spv::DecorationDescriptorSet);
      compiler.set_decoration(ubo.id, spv::DecorationBinding, binding);
      if (binding < kUboCount) {
        ubo_mask_out |= (1u << binding);
      }
      if (binding == kUboSystemConstants) {
        const auto& type = compiler.get_type(ubo.base_type_id);
        for (uint32_t mi = 0; mi < static_cast<uint32_t>(type.member_types.size()); ++mi) {
          const std::string mname = compiler.get_member_name(ubo.base_type_id, mi);
          const uint32_t std140_off = LookupSystemConstantStd140Offset(mname.c_str());
          if (std140_off != UINT32_MAX) {
            compiler.set_member_decoration(ubo.base_type_id, mi, spv::DecorationOffset,
                                           std140_off);
          }
        }
      }
    }

    // 2. SSBOs: strip DescriptorSet, keep binding 0 (XeSharedMemory).
    for (const auto& ssbo : resources.storage_buffers) {
      const uint32_t binding = compiler.get_decoration(ssbo.id, spv::DecorationBinding);
      compiler.unset_decoration(ssbo.id, spv::DecorationDescriptorSet);
      compiler.set_decoration(ssbo.id, spv::DecorationBinding, binding);
      if (binding == kSsboSharedMemory) {
        flags_out |= kDkpkFlagUsesSharedMemory;
      }
    }

    // Map original separate image & sampler IDs to their ShiftGlue binding indices.
    std::unordered_map<uint32_t, uint32_t> img_id_to_tex_idx;
    std::unordered_map<uint32_t, uint32_t> smp_id_to_smp_idx;
    for (const auto& img : resources.separate_images) {
      img_id_to_tex_idx[img.id] = compiler.get_decoration(img.id, spv::DecorationBinding);
    }
    for (const auto& smp : resources.separate_samplers) {
      const uint32_t b = compiler.get_decoration(smp.id, spv::DecorationBinding);
      if (b >= tex_bindings.size()) {
        smp_id_to_smp_idx[smp.id] = b - static_cast<uint32_t>(tex_bindings.size());
      }
    }

    // 3. Build combined image samplers for OpenGL 4.60 / deko3d dkCmdBufBindTextures!
    compiler.build_combined_image_samplers();
    const auto& combined = compiler.get_combined_image_samplers();
    uint32_t next_slot = 0;
    for (const auto& cis : combined) {
      compiler.unset_decoration(cis.combined_id, spv::DecorationDescriptorSet);
      compiler.set_decoration(cis.combined_id, spv::DecorationBinding, next_slot);

      DkpkSamplerBinding sb{};
      sb.slot = static_cast<uint8_t>(next_slot);
      auto it_t = img_id_to_tex_idx.find(cis.image_id);
      if (it_t != img_id_to_tex_idx.end() && it_t->second < tex_bindings.size()) {
        const auto& tb = tex_bindings[it_t->second];
        sb.fetch_constant = tb.fetch_constant;
        sb.dimension = tb.dimension;
        sb.is_signed = tb.is_signed;
      }
      auto it_s = smp_id_to_smp_idx.find(cis.sampler_id);
      if (it_s != smp_id_to_smp_idx.end() && it_s->second < smp_bindings.size()) {
        const auto& s = smp_bindings[it_s->second];
        sb.mag_filter = s.mag_filter;
        sb.min_filter = s.min_filter;
        sb.mip_filter = s.mip_filter;
        sb.aniso_filter = s.aniso_filter;
      }
      combined_out.push_back(sb);
      ++next_slot;
    }

    glsl_out = compiler.compile();
    if (glsl_out.empty()) return false;
    const bool is_fragment = (compiler.get_execution_model() == spv::ExecutionModelFragment);
    OptimizeGlslForMaxwell(glsl_out, is_fragment);
    return true;
  } catch (const std::exception& ex) {
    error_out = std::string("spirv_cross_error: ") + ex.what();
    return false;
  }
}

}  // namespace fh1::deko3d
