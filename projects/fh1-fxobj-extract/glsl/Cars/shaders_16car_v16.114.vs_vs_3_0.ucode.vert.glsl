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
    vec4 xe_var_registers[1];
    xe_var_registers[0] = vec4(0.0);
    uint _95 = uint(gl_VertexIndex);
    uint _100 = (_95 != xe_uniform_system_constants.line_loop_closing_index) ? _95 : 0u;
    bool _107 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _116;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _107)
    {
        _116 = ((_100 >> 8u) & 16711935u) | ((_100 & 16711935u) << 8u);
    }
    else
    {
        _116 = _100;
    }
    uint _125;
    if (_107 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _125 = bitfieldInsert(_116 >> 16u, _116, 16, 16);
    }
    else
    {
        _125 = _116;
    }
    xe_var_registers[0].x = float(clamp((_125 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _147;
    int _148 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_148)
        {
            case 0:
            {
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                xe_var_registers[0] = vec4(0.0);
                bool _168 = xe_uniform_float_constants.float_constants[0].y == 0.0;
                xe_var_predicate = _168;
                xe_var_previous_scalar = _168 ? 0.0 : xe_uniform_float_constants.float_constants[0].y;
                if (!xe_var_predicate)
                {
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 89);
                    xe_var_registers[0] = vec4(0.0);
                }
                break;
            }
        }
        break;
    }
    uint _248 = xe_uniform_system_constants.flags & 1024u;
    bool _249 = _248 != 0u;
    float _250 = 1.0 / gl_Position.w;
    float _251 = _249 ? gl_Position.w : _250;
    uint _254 = xe_uniform_system_constants.flags & 256u;
    bool _255 = _254 != 0u;
    vec2 _256 = gl_Position.xy * _251;
    bvec2 _257 = bvec2(_255);
    vec2 _258 = mix(gl_Position.xy, _256, _257);
    uint _261 = xe_uniform_system_constants.flags & 512u;
    bool _262 = _261 != 0u;
    float _263 = gl_Position.z * _251;
    float _264 = _262 ? _263 : gl_Position.z;
    vec3 _265 = vec3(_258, _264);
    vec3 _270 = _265 * xe_uniform_system_constants.ndc_scale;
    vec3 _274 = xe_uniform_system_constants.ndc_offset * _251;
    vec3 _275 = _270 + _274;
    vec4 _276 = vec4(_275, _251);
    gl_Position = _276;
}

