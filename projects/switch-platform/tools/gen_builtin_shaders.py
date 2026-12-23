#!/usr/bin/env python3
"""Compile built-in Switch deko3d shaders (Swap Blit + Gamma LUT,
RectangleList & PointSprite Geometry Shaders, 3D-Engine EDRAM Resolve Copy
Color/Depth, and Xenos ABI self-test VS/PS) with devkitPro uam.exe into
projects/switch-platform/src/deko3d_builtin_shaders.h."""

import os
import pathlib
import subprocess
import tempfile

DKP = pathlib.Path(
    os.environ.get(
        "FH1_DEVKITPRO",
        r"E:\AI\RealRacing3-switch\.tools\devkitPro\msys64\opt\devkitpro",
    )
)
UAM = DKP / "tools" / "bin" / "uam.exe"
OUT_H = pathlib.Path(r"E:\AI\FH1_SWITCH\projects\switch-platform\src\deko3d_builtin_shaders.h")

def _make_rect_list_gs(n_interp: int) -> str:
    decls_in = "\n".join(
        f"layout(location = {i}) in vec4 in_i{i}[];" for i in range(n_interp)
    )
    decls_out = "\n".join(
        f"layout(location = {i}) out vec4 out_i{i};" for i in range(n_interp)
    )
    emit_copy = "\n".join(
        f"  out_i{i} = in_i{i}[idx];" for i in range(n_interp)
    )
    emit_diag = "\n".join(
        f"  out_i{i} = in_i{i}[a] + in_i{i}[b] - in_i{i}[c];" for i in range(n_interp)
    )
    return f"""#version 460
layout(triangles) in;
layout(triangle_strip, max_vertices = 4) out;
{decls_in}
{decls_out}

void emit_existing(int idx) {{
  gl_Position = gl_in[idx].gl_Position;
{emit_copy}
  EmitVertex();
}}

void emit_fourth(int a, int b, int c) {{
  gl_Position = gl_in[a].gl_Position + gl_in[b].gl_Position - gl_in[c].gl_Position;
{emit_diag}
  EmitVertex();
}}

void main() {{
  vec2 p0 = gl_in[0].gl_Position.xy / max(abs(gl_in[0].gl_Position.w), 1e-6);
  vec2 p1 = gl_in[1].gl_Position.xy / max(abs(gl_in[1].gl_Position.w), 1e-6);
  vec2 p2 = gl_in[2].gl_Position.xy / max(abs(gl_in[2].gl_Position.w), 1e-6);
  vec2 e01 = p1 - p0;
  vec2 e12 = p2 - p1;
  vec2 e20 = p0 - p2;
  float d01 = dot(e01, e01);
  float d12 = dot(e12, e12);
  float d20 = dot(e20, e20);
  int corner = 0, diagA = 1, diagB = 2;
  if (d20 >= d12 && d20 >= d01) {{
    corner = 1; diagA = 0; diagB = 2;
  }} else if (d01 >= d12 && d01 >= d20) {{
    corner = 2; diagA = 0; diagB = 1;
  }}
  emit_existing(corner);
  emit_existing(diagA);
  emit_existing(diagB);
  emit_fourth(diagA, diagB, corner);
  EndPrimitive();
}}
"""


def _make_point_sprite_gs(n_interp: int) -> str:
    decls_in = "\n".join(
        f"layout(location = {i}) in vec4 in_i{i}[];" for i in range(n_interp)
    )
    decls_out = "\n".join(
        f"layout(location = {i}) out vec4 out_i{i};" for i in range(n_interp)
    )
    emit_pt = "\n".join(
        f"  out_i{i} = in_i{i}[0];" for i in range(n_interp)
    )
    return f"""#version 460
layout(points) in;
layout(triangle_strip, max_vertices = 4) out;
layout(binding = 0, std140) uniform XeSystemConstants {{
  uint flags;
  uint vertex_index_load_address;
  uint vertex_index_endian;
  uint line_loop_closing_index;
  int  vertex_base_index;
  uint vertex_index_reset;
  uint compute_memexport_vertex_count;
  uint _pad0;
  vec4 user_clip_planes[6];
  uint vertex_index_min;
  uint vertex_index_max;
  uint _pad1a;
  uint _pad1b;
  vec3 ndc_scale;
  float point_vertex_diameter_min;
  vec3 ndc_offset;
  float point_vertex_diameter_max;
  vec2 point_constant_diameter;
  vec2 point_screen_diameter_to_ndc_radius;
}} xe_sys;
{decls_in}
{decls_out}

void emit_corner(vec4 center, vec2 offset) {{
  gl_Position = vec4(center.xy + offset * center.w, center.zw);
{emit_pt}
  EmitVertex();
}}

void main() {{
  vec4 c = gl_in[0].gl_Position;
  vec2 r = max(xe_sys.point_constant_diameter, vec2(1.0)) *
           xe_sys.point_screen_diameter_to_ndc_radius;
  emit_corner(c, vec2(-r.x, -r.y));
  emit_corner(c, vec2( r.x, -r.y));
  emit_corner(c, vec2(-r.x,  r.y));
  emit_corner(c, vec2( r.x,  r.y));
  EndPrimitive();
}}
"""


SHADERS = {
    "kBuiltinSwapVsDksh": (
        "vert",
        """#version 460
layout(location = 0) out vec2 v_uv;
void main() {
  // Under DkDeviceFlags_OriginUpperLeft, NDC (-1,-1) is bottom-left (v=1)
  // and NDC (-1,+1) is top-left (v=0), matching Direct3D / resolved RTs.
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  v_uv = vec2((gl_VertexID == 1) ? 2.0 : 0.0,
              (gl_VertexID == 2) ? -1.0 : 1.0);
  gl_Position = vec4(pos, 0.0, 1.0);
}
""",
    ),
    "kBuiltinSwapPsDksh": (
        "frag",
        """#version 460
layout(binding = 0, std140) uniform SwapBlitParams {
  vec4 params;       // x = gamma_lut_enable, y = flip_y, z = scale_x, w = scale_y
  vec4 fxaa_params;  // x = fxaa_enable, y = inv_w, z = inv_h, w = swap_rb
} u_swap;
layout(binding = 0) uniform sampler2DArray u_frontbuf;
layout(binding = 1) uniform sampler2D u_gamma_lut;
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;

void main() {
  vec2 uv = v_uv;
  if (u_swap.params.y > 0.5) uv.y = 1.0 - uv.y;
  uv *= u_swap.params.zw;
  // Clamp bilinear & FXAA taps strictly inside active texel centers
  // [0.5*px, params.zw - 0.5*px] to prevent right/bottom padding bleed
  // when upscaling sub-rects inside a padded RT.
  vec2 px = u_swap.fxaa_params.yz * u_swap.params.zw;
  vec2 uv_min = 0.5 * px;
  vec2 uv_max = max(u_swap.params.zw - 0.5 * px, uv_min);
  vec2 uv_c = clamp(uv, uv_min, uv_max);
  vec3 rgb = textureLod(u_frontbuf, vec3(uv_c, 0.0), 0.0).rgb;

  // Lightweight single-pass FXAA 3.11 edge anti-aliasing (<0.5 ms on Maxwell).
  if (u_swap.fxaa_params.x > 0.5) {
    vec3 lw = (u_swap.fxaa_params.w > 0.5) ? vec3(0.114, 0.587, 0.299)
                                           : vec3(0.299, 0.587, 0.114);
    vec3 rgbNW = textureLod(u_frontbuf, vec3(clamp(uv_c + vec2(-px.x, -px.y), uv_min, uv_max), 0.0), 0.0).rgb;
    vec3 rgbNE = textureLod(u_frontbuf, vec3(clamp(uv_c + vec2( px.x, -px.y), uv_min, uv_max), 0.0), 0.0).rgb;
    vec3 rgbSW = textureLod(u_frontbuf, vec3(clamp(uv_c + vec2(-px.x,  px.y), uv_min, uv_max), 0.0), 0.0).rgb;
    vec3 rgbSE = textureLod(u_frontbuf, vec3(clamp(uv_c + vec2( px.x,  px.y), uv_min, uv_max), 0.0), 0.0).rgb;
    float lM  = dot(rgb,   lw);
    float lNW = dot(rgbNW, lw);
    float lNE = dot(rgbNE, lw);
    float lSW = dot(rgbSW, lw);
    float lSE = dot(rgbSE, lw);
    float lMin = min(lM, min(min(lNW, lNE), min(lSW, lSE)));
    float lMax = max(lM, max(max(lNW, lNE), max(lSW, lSE)));
    if (lMax - lMin >= max(0.0312, lMax * 0.125)) {
      vec2 dir;
      dir.x = -((lNW + lNE) - (lSW + lSE));
      dir.y =  ((lNW + lSW) - (lNE + lSE));
      float dirReduce = max((lNW + lNE + lSW + lSE) * 0.03125, 0.0078125);
      float rcpDirMin = 1.0 / (min(abs(dir.x), abs(dir.y)) + dirReduce);
      dir = clamp(dir * rcpDirMin, vec2(-8.0), vec2(8.0)) * px;
      vec3 rgbA = 0.5 * (
          textureLod(u_frontbuf, vec3(clamp(uv_c + dir * (1.0 / 3.0 - 0.5), uv_min, uv_max), 0.0), 0.0).rgb +
          textureLod(u_frontbuf, vec3(clamp(uv_c + dir * (2.0 / 3.0 - 0.5), uv_min, uv_max), 0.0), 0.0).rgb);
      vec3 rgbB = rgbA * 0.5 + 0.25 * (
          textureLod(u_frontbuf, vec3(clamp(uv_c + dir * -0.5, uv_min, uv_max), 0.0), 0.0).rgb +
          textureLod(u_frontbuf, vec3(clamp(uv_c + dir *  0.5, uv_min, uv_max), 0.0), 0.0).rgb);
      float lB = dot(rgbB, lw);
      rgb = (lB < lMin || lB > lMax) ? rgbA : rgbB;
    }
  }

  if (u_swap.fxaa_params.w > 0.5) {
    rgb = rgb.bgr;
  }

  // Pass 28: Sample 256x1 hardware-cached RGBA8 gamma LUT texture (eliminates
  // Maxwell divergent UBO LDC 32x warp serialization & 4 KiB per-frame push!).
  if (u_swap.params.x > 0.5) {
    vec3 u = clamp(rgb, 0.0, 1.0) * (255.0 / 256.0) + (0.5 / 256.0);
    rgb.r = textureLod(u_gamma_lut, vec2(u.r, 0.5), 0.0).r;
    rgb.g = textureLod(u_gamma_lut, vec2(u.g, 0.5), 0.0).g;
    rgb.b = textureLod(u_gamma_lut, vec2(u.b, 0.5), 0.0).b;
  }
  o_color = vec4(rgb, 1.0);
}
""",
    ),
    "kBuiltinResolveCopyColorPsDksh": (
        "frag",
        """#version 460
layout(binding = 0, std140) uniform ResolveCopyParams {
  ivec4 src_offset_and_bounds;  // xy = src pixel offset, zw = src max (w-1, h-1)
  vec4  color_scale;            // xyz = exp2(color_exp_bias), w < 0 => copy_dest_swap (R<->B)
} u_rc;
layout(binding = 0) uniform sampler2D u_src;
layout(location = 0) out vec4 o_color;
void main() {
  ivec2 coord = clamp(ivec2(gl_FragCoord.xy) + u_rc.src_offset_and_bounds.xy,
                      ivec2(0), u_rc.src_offset_and_bounds.zw);
  vec4 c = texelFetch(u_src, coord, 0);
  vec3 rgb = (u_rc.color_scale.w < 0.0) ? c.bgr : c.rgb;
  o_color = vec4(rgb * u_rc.color_scale.rgb, c.a);
}
""",
    ),
    "kBuiltinResolveCopyDepthPsDksh": (
        "frag",
        """#version 460
layout(binding = 0, std140) uniform ResolveCopyParams {
  ivec4 src_offset_and_bounds;  // xy = src pixel offset, zw = src max (w-1, h-1)
  vec4  depth_params;           // x = scale (2.0 if float24 remap else 1.0)
} u_rc;
layout(binding = 0) uniform sampler2D u_depth;
layout(location = 0) out vec4 o_color;
void main() {
  ivec2 coord = clamp(ivec2(gl_FragCoord.xy) + u_rc.src_offset_and_bounds.xy,
                      ivec2(0), u_rc.src_offset_and_bounds.zw);
  float d = texelFetch(u_depth, coord, 0).r * u_rc.depth_params.x;
  o_color = vec4(d, d, d, 1.0);
}
""",
    ),
    # Pass 28: Interpolator-tiered Geometry Shaders (0/1/2/4/8/16) replace the
    # monolithic 209-GPR / 7,680 B 16-vec4 GS with ~14-20 GPR / ~512-768 B shaders
    # for ic <= 1 (90%+ of FH1 post-process, HUD, UI, map, and cubemap quads!).
    "kBuiltinRectListGs0Dksh":  ("geom", _make_rect_list_gs(0)),
    "kBuiltinRectListGs1Dksh":  ("geom", _make_rect_list_gs(1)),
    "kBuiltinRectListGs2Dksh":  ("geom", _make_rect_list_gs(2)),
    "kBuiltinRectListGs4Dksh":  ("geom", _make_rect_list_gs(4)),
    "kBuiltinRectListGs8Dksh":  ("geom", _make_rect_list_gs(8)),
    "kBuiltinRectListGsDksh":   ("geom", _make_rect_list_gs(16)),
    "kBuiltinPointSpriteGs0Dksh":  ("geom", _make_point_sprite_gs(0)),
    "kBuiltinPointSpriteGs1Dksh":  ("geom", _make_point_sprite_gs(1)),
    "kBuiltinPointSpriteGs4Dksh":  ("geom", _make_point_sprite_gs(4)),
    "kBuiltinPointSpriteGsDksh":   ("geom", _make_point_sprite_gs(16)),
    "kBuiltinTestXenosVsDksh": (
        "vert",
        """#version 460
layout(binding = 0, std140) uniform XeSystemConstants {
  uint flags;
  uint vertex_index_load_address;
  uint vertex_index_endian;
  uint line_loop_closing_index;
  int  vertex_base_index;
  uint vertex_index_reset;
  uint compute_memexport_vertex_count;
  uint _pad0;
  vec4 user_clip_planes[6];
  uint vertex_index_min;
  uint vertex_index_max;
  uint _pad1a;
  uint _pad1b;
  vec3 ndc_scale;
  float point_vertex_diameter_min;
  vec3 ndc_offset;
  float point_vertex_diameter_max;
} xe_sys;
layout(binding = 1, std140) uniform XeFloatConstants {
  vec4 c[256];
} xe_fc;
layout(binding = 4, std140) uniform XeFetchConstants {
  uvec4 vf[48];
} xe_fetch;
layout(binding = 0, std430) readonly buffer XeSharedMemory {
  uint words[];
} xe_mem;
layout(location = 0) out vec4 v_interp0;
void main() {
  uint v = uint(gl_VertexID + xe_sys.vertex_base_index);
  uint vb_base_word = (xe_fetch.vf[0].x & ~3u) >> 2u;
  uint base = vb_base_word + v * 8u;
  vec4 pos = vec4(uintBitsToFloat(xe_mem.words[base + 0u]),
                  uintBitsToFloat(xe_mem.words[base + 1u]),
                  uintBitsToFloat(xe_mem.words[base + 2u]),
                  uintBitsToFloat(xe_mem.words[base + 3u]));
  vec4 col = vec4(uintBitsToFloat(xe_mem.words[base + 4u]),
                  uintBitsToFloat(xe_mem.words[base + 5u]),
                  uintBitsToFloat(xe_mem.words[base + 6u]),
                  uintBitsToFloat(xe_mem.words[base + 7u]));
  gl_Position = vec4(pos.xyz * xe_sys.ndc_scale + xe_sys.ndc_offset, pos.w);
  v_interp0 = col * xe_fc.c[0];
}
""",
    ),
    "kBuiltinTestXenosPsDksh": (
        "frag",
        """#version 460
layout(binding = 2, std140) uniform XeFloatConstants {
  vec4 c[256];
} xe_fc;
layout(binding = 0) uniform sampler2DArray u_tex0;
layout(location = 0) in vec4 v_interp0;
layout(location = 0) out vec4 o_color0;
void main() {
  vec4 t = textureLod(u_tex0, vec3(v_interp0.xy, 0.0), 0.0);
  o_color0 = vec4(mix(v_interp0.rgb, t.rgb, xe_fc.c[0].a), 1.0);
}
""",
    ),
    "kBuiltinDiagUbo0VsDksh": (
        "vert",
        """#version 460
layout(binding = 0, std140) uniform XeSystemConstants {
  uint flags;
  uint vertex_index_load_address;
  uint vertex_index_endian;
  uint line_loop_closing_index;
  int  vertex_base_index;
  uint vertex_index_reset;
  uint compute_memexport_vertex_count;
  uint _pad0;
  vec4 user_clip_planes[6];
  uint vertex_index_min;
  uint vertex_index_max;
  uint _pad1a;
  uint _pad1b;
  vec3 ndc_scale;
  float point_vertex_diameter_min;
  vec3 ndc_offset;
  float point_vertex_diameter_max;
} xe_sys;
layout(location = 0) out vec4 v_interp0;
void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  gl_Position = vec4(pos, 0.0, 1.0);
  v_interp0 = vec4(xe_sys.ndc_scale, 1.0);
}
""",
    ),
    "kBuiltinDiagUbo4VsDksh": (
        "vert",
        """#version 460
layout(binding = 4, std140) uniform XeFetchConstants {
  uvec4 vf[48];
} xe_fetch;
layout(location = 0) out vec4 v_interp0;
void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  gl_Position = vec4(pos, 0.0, 1.0);
  uint w = xe_fetch.vf[0].x;
  v_interp0 = vec4(float((w >> 16u) & 0xFFu) / 255.0,
                   float((w >> 8u)  & 0xFFu) / 255.0,
                   float(w & 0xFFu) / 255.0, 1.0);
}
""",
    ),
    "kBuiltinDiagSsboC0VsDksh": (
        "vert",
        """#version 460
layout(binding = 0, std430) readonly buffer XeSharedMemory {
  uint words[];
} xe_mem;
layout(location = 0) out vec4 v_interp0;
void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  gl_Position = vec4(pos, 0.0, 1.0);
  v_interp0 = vec4(uintBitsToFloat(xe_mem.words[0u]),
                   uintBitsToFloat(xe_mem.words[1u]),
                   uintBitsToFloat(xe_mem.words[2u]), 1.0);
}
""",
    ),
    "kBuiltinDiagSsboDynVsDksh": (
        "vert",
        """#version 460
layout(binding = 4, std140) uniform XeFetchConstants {
  uvec4 vf[48];
} xe_fetch;
layout(binding = 0, std430) readonly buffer XeSharedMemory {
  uint words[];
} xe_mem;
layout(location = 0) out vec4 v_interp0;
void main() {
  vec2 pos = vec2((gl_VertexID == 1) ? 3.0 : -1.0,
                  (gl_VertexID == 2) ? 3.0 : -1.0);
  gl_Position = vec4(pos, 0.0, 1.0);
  uint base = (xe_fetch.vf[0].x & ~3u) >> 2u;
  v_interp0 = vec4(uintBitsToFloat(xe_mem.words[base + 4u]),
                   uintBitsToFloat(xe_mem.words[base + 5u]),
                   uintBitsToFloat(xe_mem.words[base + 6u]), 1.0);
}
""",
    ),
}


def main() -> None:
    lines = [
        "// SPDX-License-Identifier: BSD-3-Clause",
        "// AUTO-GENERATED by projects/switch-platform/tools/gen_builtin_shaders.py via uam.exe.",
        "#pragma once",
        "#include <cstddef>",
        "#include <cstdint>",
        "",
        "namespace fh1::deko3d {",
        "",
    ]
    with tempfile.TemporaryDirectory() as td:
        tdir = pathlib.Path(td)
        for name, (stage, src) in SHADERS.items():
            in_p = tdir / f"{name}.{stage}"
            out_p = tdir / f"{name}.dksh"
            in_p.write_text(src, encoding="ascii")
            r = subprocess.run([str(UAM), "-s", stage, "-o", str(out_p), str(in_p)],
                               capture_output=True, text=True)
            if r.returncode != 0:
                raise RuntimeError(f"uam failed for {name}: {r.stdout}\n{r.stderr}")
            data = out_p.read_bytes()
            assert data[:4] == b"DKSH"
            lines.append(f"alignas(16) inline constexpr uint8_t {name}[{len(data)}] = {{")
            for i in range(0, len(data), 16):
                chunk = ", ".join(f"0x{b:02X}" for b in data[i : i + 16])
                lines.append(f"  {chunk},")
            lines.append("};")
            lines.append("")
            print(f"OK {name}: {len(data)} bytes")
    lines.append("}  // namespace fh1::deko3d")
    OUT_H.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"Wrote {OUT_H}")


if __name__ == "__main__":
    main()
