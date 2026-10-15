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
    vec4 float_constants[1];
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
    vec4 xe_var_registers[57];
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
    xe_var_registers[14] = vec4(0.0);
    xe_var_registers[15] = vec4(0.0);
    xe_var_registers[16] = vec4(0.0);
    xe_var_registers[17] = vec4(0.0);
    xe_var_registers[18] = vec4(0.0);
    xe_var_registers[19] = vec4(0.0);
    xe_var_registers[20] = vec4(0.0);
    xe_var_registers[21] = vec4(0.0);
    xe_var_registers[22] = vec4(0.0);
    xe_var_registers[23] = vec4(0.0);
    xe_var_registers[24] = vec4(0.0);
    xe_var_registers[25] = vec4(0.0);
    xe_var_registers[26] = vec4(0.0);
    xe_var_registers[27] = vec4(0.0);
    xe_var_registers[28] = vec4(0.0);
    xe_var_registers[29] = vec4(0.0);
    xe_var_registers[30] = vec4(0.0);
    xe_var_registers[31] = vec4(0.0);
    xe_var_registers[32] = vec4(0.0);
    xe_var_registers[33] = vec4(0.0);
    xe_var_registers[34] = vec4(0.0);
    xe_var_registers[35] = vec4(0.0);
    xe_var_registers[36] = vec4(0.0);
    xe_var_registers[37] = vec4(0.0);
    xe_var_registers[38] = vec4(0.0);
    xe_var_registers[39] = vec4(0.0);
    xe_var_registers[40] = vec4(0.0);
    xe_var_registers[41] = vec4(0.0);
    xe_var_registers[42] = vec4(0.0);
    xe_var_registers[43] = vec4(0.0);
    xe_var_registers[44] = vec4(0.0);
    xe_var_registers[45] = vec4(0.0);
    xe_var_registers[46] = vec4(0.0);
    xe_var_registers[47] = vec4(0.0);
    xe_var_registers[48] = vec4(0.0);
    xe_var_registers[49] = vec4(0.0);
    xe_var_registers[50] = vec4(0.0);
    xe_var_registers[51] = vec4(0.0);
    xe_var_registers[52] = vec4(0.0);
    xe_var_registers[53] = vec4(0.0);
    xe_var_registers[54] = vec4(0.0);
    xe_var_registers[55] = vec4(0.0);
    xe_var_registers[56] = vec4(0.0);
    uint _208 = uint(gl_VertexIndex);
    uint _212 = (_208 != xe_uniform_system_constants.line_loop_closing_index) ? _208 : 0u;
    bool _218 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _227;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _218)
    {
        _227 = ((_212 >> 8u) & 16711935u) | ((_212 & 16711935u) << 8u);
    }
    else
    {
        _227 = _212;
    }
    uint _235;
    if (_218 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _235 = bitfieldInsert(_227 >> 16u, _227, 16, 16);
    }
    else
    {
        _235 = _227;
    }
    xe_var_registers[0].x = float(clamp((_235 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _254;
    int _255 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_255)
        {
            case 0:
            {
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                xe_var_registers[0] = vec4(0.0);
                vec4 _274 = xe_var_registers[25];
                float _279 = abs(xe_uniform_float_constants.float_constants[0].x) - abs(_274.y);
                xe_var_previous_scalar = _279;
                vec4 _281 = xe_var_registers[56];
                _281.z = trunc(xe_var_registers[xe_var_loop_address.x + 43].z);
                xe_var_registers[56] = _281;
                vec4 _284 = xe_var_registers[7];
                _284.x = _279;
                _284.y = _279;
                xe_var_registers[7] = _284;
                xe_var_tfetch_gradients_v = xe_var_registers[12].xxx;
                break;
            }
        }
        break;
    }
    uint _351 = xe_uniform_system_constants.flags & 1024u;
    bool _352 = _351 != 0u;
    float _353 = 1.0 / gl_Position.w;
    float _354 = _352 ? gl_Position.w : _353;
    uint _357 = xe_uniform_system_constants.flags & 256u;
    bool _358 = _357 != 0u;
    vec2 _359 = gl_Position.xy * _354;
    bvec2 _360 = bvec2(_358);
    vec2 _361 = mix(gl_Position.xy, _359, _360);
    uint _364 = xe_uniform_system_constants.flags & 512u;
    bool _365 = _364 != 0u;
    float _366 = gl_Position.z * _354;
    float _367 = _365 ? _366 : gl_Position.z;
    vec3 _368 = vec3(_361, _367);
    vec3 _372 = _368 * xe_uniform_system_constants.ndc_scale;
    vec3 _375 = xe_uniform_system_constants.ndc_offset * _354;
    vec3 _376 = _372 + _375;
    vec4 _377 = vec4(_376, _354);
    gl_Position = _377;
}

