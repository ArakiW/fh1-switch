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
    vec4 float_constants[256];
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
    vec4 xe_var_registers[1];
    xe_var_registers[0] = vec4(0.0);
    uint _96 = uint(gl_VertexIndex);
    uint _101 = (_96 != xe_uniform_system_constants.line_loop_closing_index) ? _96 : 0u;
    bool _108 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _117;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _108)
    {
        _117 = ((_101 >> 8u) & 16711935u) | ((_101 & 16711935u) << 8u);
    }
    else
    {
        _117 = _101;
    }
    uint _126;
    if (_108 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _126 = bitfieldInsert(_117 >> 16u, _117, 16, 16);
    }
    else
    {
        _126 = _117;
    }
    xe_var_registers[0].x = float(clamp((_126 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _148;
    int _149 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_149)
        {
            case 0:
            {
                uint _156 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_156, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_156 == 0u)
                {
                    _148 = 452;
                    _149 = _148;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].z & 1073741824u) != 0u))
                {
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                    xe_var_registers[0] = vec4(0.0);
                    xe_var_predicate = (abs(xe_var_registers[xe_var_loop_address.x + 54].w) == 0.0) && (xe_uniform_float_constants.float_constants[231].w == 0.0);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[144].w + xe_uniform_float_constants.float_constants[144].x;
                    if (!xe_var_predicate)
                    {
                        float _213 = -xe_uniform_float_constants.float_constants[35].x;
                        xe_var_previous_scalar = _213 + _213;
                    }
                    xe_var_registers[xe_var_loop_address.x + 54] = vec4(vec2(0.0).y, vec2(0.0, 1.0).x, vec2(0.0, 1.0).x, vec2(0.0).x);
                    break;
                }
                break;
            }
        }
        break;
    }
    uint _225 = xe_uniform_system_constants.flags & 1024u;
    bool _226 = _225 != 0u;
    float _227 = 1.0 / gl_Position.w;
    float _228 = _226 ? gl_Position.w : _227;
    uint _230 = xe_uniform_system_constants.flags & 256u;
    bool _231 = _230 != 0u;
    vec2 _232 = gl_Position.xy * _228;
    bvec2 _233 = bvec2(_231);
    vec2 _234 = mix(gl_Position.xy, _232, _233);
    uint _237 = xe_uniform_system_constants.flags & 512u;
    bool _238 = _237 != 0u;
    float _239 = gl_Position.z * _228;
    float _240 = _238 ? _239 : gl_Position.z;
    vec3 _241 = vec3(_234, _240);
    vec3 _246 = _241 * xe_uniform_system_constants.ndc_scale;
    vec3 _250 = xe_uniform_system_constants.ndc_offset * _228;
    vec3 _251 = _246 + _250;
    vec4 _252 = vec4(_251, _228);
    gl_Position = _252;
}

