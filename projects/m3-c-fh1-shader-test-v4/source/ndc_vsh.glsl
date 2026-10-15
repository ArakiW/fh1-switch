#version 460

// Hand-written GLSL vertex shader: FH1-style NDC transform
//
// v4 关键: 不引用任何 Xenos state (XeSystemConstants UBO), flags 直接作
// uniform 传入, 避免 Eden deko3d backend 的 Xenos constants bridge
// unmapped memory 触发.
//
// Bentley_paint.00.vs_vs_3_0 的 NDC transform GLSL 等价翻译:
//   _110 = (flags & 1024) ? gl_Position.w : 1/gl_Position.w
//   _117 = mix(gl_Position.xy, gl_Position.xy * _110, bvec2(flags & 256))
//   _123 = (flags & 512) ? gl_Position.z * _110 : gl_Position.z
//   gl_Position = vec4(_117, _123, _110) * ndc_scale + ndc_offset

layout(location = 0) in vec4 inPos;
layout(location = 1) in vec4 inColor;

layout(location = 0) out vec4 outColor;

layout(binding = 0, std140) uniform NdcConstants {
    uint  flags;           // Xenos flags: 0 / 256 / 512 / 1024 bitmask
    float ndc_scale_x;
    float ndc_scale_y;
    float ndc_scale_z;
    float ndc_offset_x;
    float ndc_offset_y;
    float ndc_offset_z;
} ndc;

void main() {
    float _110 = (ndc.flags & 1024u) != 0u ? inPos.w : (1.0 / inPos.w);
    vec2  _117 = mix(inPos.xy, inPos.xy * _110, bvec2((ndc.flags & 256u) != 0u));
    float _123 = (ndc.flags & 512u) != 0u ? (inPos.z * _110) : inPos.z;
    vec3  _124 = vec3(_117, _123);
    vec3  scaled = _124 * vec3(ndc.ndc_scale_x, ndc.ndc_scale_y, ndc.ndc_scale_z);
    vec3  offset = vec3(ndc.ndc_offset_x, ndc.ndc_offset_y, ndc.ndc_offset_z) * _110;
    gl_Position = vec4(scaled + offset, _110);
    outColor = inColor;
}