#version 310 es

#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_UNROLL
#define SPIRV_CROSS_LOOP
#define gl_VertexIndex gl_VertexID
#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_UNROLL
#define SPIRV_CROSS_LOOP
#define gl_VertexIndex gl_VertexID
#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_UNROLL
#define SPIRV_CROSS_LOOP
#define gl_VertexIndex gl_VertexID
#define SPIRV_CROSS_FLATTEN
#define SPIRV_CROSS_BRANCH
#define SPIRV_CROSS_UNROLL
#define SPIRV_CROSS_LOOP
#define gl_VertexIndex gl_VertexID
layout(binding = 0, std140) uniform XeSystemConstants {
uint flags;
uint vertex_index_load_address;
uint vertex_index_endian;
uint line_loop_closing_index;
int vertex_base_index;
uint vertex_index_reset;
uint compute_memexport_vertex_count;
vec4 user_clip_planes[6];
uint vertex_index_min;
uint vertex_index_max;
vec3 ndc_scale;
float point_vertex_diameter_min;
vec3 ndc_offset;
float point_vertex_diameter_max;
vec2 point_constant_diameter;
vec2 point_screen_diameter_to_ndc_radius;
uint textures_resolution_scaled;
uvec4 texture_swizzled_signs[2];
uvec4 texture_swizzles[4];
float alpha_test_reference;
uint alpha_to_mask;
uint edram_32bpp_tile_pitch_dwords_scaled;
uint edram_depth_base_dwords_scaled;
vec4 color_exp_bias;
float edram_poly_offset_front_scale;
float edram_poly_offset_back_scale;
float edram_poly_offset_front_offset;
float edram_poly_offset_back_offset;
uvec2 edram_stencil_front;
uvec2 edram_stencil_back;
uvec4 edram_rt_base_dwords_scaled;
uvec4 edram_rt_format_flags;
uvec4 edram_rt_blend_factors_ops;
uvec4 edram_rt_keep_mask[2];
vec4 edram_rt_clamp[4];
vec4 edram_blend_constant;
} xe_uniform_system_constants;

layout(binding = 1, std140) uniform XeFloatConstants {
    vec4 float_constants[6];
} xe_uniform_float_constants;

layout(binding = 3, std140) uniform XeBoolLoopConstants {
    uvec4 bool_constants[2];
    uvec4 loop_constants[8];
} xe_uniform_bool_loop_constants;

layout(binding = 4, std140) uniform XeFetchConstants {
    uvec4 fetch_constants[48];
} xe_uniform_fetch_constants;

layout(binding = 0, std430) readonly buffer XeSharedMemory {
    uint shared_memory[];
} xe_shared_memory;

void main()
{
    bool xe_var_predicate = false;
    uvec4 xe_var_loop_count = uvec4(0u);
    int xe_var_address_register = 0;
    ivec4 xe_var_loop_address = ivec4(0);
    float xe_var_previous_scalar = 0.0;
    int xe_var_vfetch_address = 0;
    float xe_var_tfetch_lod = 0.0;
    vec3 xe_var_tfetch_gradients_h = vec3(0.0);
    vec3 xe_var_tfetch_gradients_v = vec3(0.0);
    vec4 xe_var_registers[14];
    xe_var_registers[0] = vec4(0.0);
    xe_var_registers[1] = vec4(0.0);
    xe_var_registers[2] = vec4(0.0);
    xe_var_registers[3] = vec4(0.0);
    xe_var_registers[4] = vec4(0.0);
    xe_var_registers[5] = vec4(0.0);
    xe_var_registers[6] = vec4(0.0);
    xe_var_registers[7] = vec4(0.0);
    xe_var_registers[8] = vec4(0.0);
    xe_var_registers[9] = vec4(0.0);
    xe_var_registers[10] = vec4(0.0);
    xe_var_registers[11] = vec4(0.0);
    xe_var_registers[12] = vec4(0.0);
    xe_var_registers[13] = vec4(0.0);
    uint _121 = uint(gl_VertexIndex);
    uint _125 = (_121 != xe_uniform_system_constants.line_loop_closing_index) ? _121 : 0u;
    bool _132 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _141;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _132)
    {
        _141 = ((_125 >> 8u) & 16711935u) | ((_125 & 16711935u) << 8u);
    }
    else
    {
        _141 = _125;
    }
    uint _150;
    if (_132 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _150 = bitfieldInsert(_141 >> 16u, _141, 16, 16);
    }
    else
    {
        _150 = _141;
    }
    xe_var_registers[0].x = float(clamp((_150 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    SPIRV_CROSS_LOOP
    for (;;)
    {
        xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[4].w) - (-xe_var_registers[13].w);
        xe_var_previous_scalar = floor(-xe_uniform_float_constants.float_constants[5].w);
        xe_var_previous_scalar = float((-xe_uniform_float_constants.float_constants[3].w) == 0.0);
        break;
    }
    uint _210 = xe_uniform_system_constants.flags & 1024u;
    bool _211 = _210 != 0u;
    float _212 = 1.0 / gl_Position.w;
    float _213 = _211 ? gl_Position.w : _212;
    uint _216 = xe_uniform_system_constants.flags & 256u;
    bool _217 = _216 != 0u;
    vec2 _218 = gl_Position.xy * _213;
    bvec2 _219 = bvec2(_217);
    vec2 _220 = mix(gl_Position.xy, _218, _219);
    uint _223 = xe_uniform_system_constants.flags & 512u;
    bool _224 = _223 != 0u;
    float _225 = gl_Position.z * _213;
    float _226 = _224 ? _225 : gl_Position.z;
    vec3 _227 = vec3(_220, _226);
    vec3 _231 = _227 * xe_uniform_system_constants.ndc_scale;
    vec3 _234 = xe_uniform_system_constants.ndc_offset * _213;
    vec3 _235 = _231 + _234;
    vec4 _236 = vec4(_235, _213);
    gl_Position = _236;
}

