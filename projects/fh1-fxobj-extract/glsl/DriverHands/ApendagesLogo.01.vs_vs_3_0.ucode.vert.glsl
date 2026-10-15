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
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        if (xe_var_predicate)
        {
            xe_var_predicate = (xe_uniform_float_constants.float_constants[2].w == 0.0) && (xe_uniform_float_constants.float_constants[1].w >= 0.0);
            xe_var_previous_scalar = xe_uniform_float_constants.float_constants[4].w + xe_uniform_float_constants.float_constants[4].x;
            if (!xe_var_predicate)
            {
                float _120 = abs(xe_uniform_float_constants.float_constants[5].x);
                xe_var_previous_scalar = _120 + _120;
            }
        }
        SPIRV_CROSS_BRANCH
        if (xe_var_predicate)
        {
        }
        break;
    }
    uint _130 = xe_uniform_system_constants.flags & 1024u;
    bool _131 = _130 != 0u;
    float _132 = 1.0 / gl_Position.w;
    float _133 = _131 ? gl_Position.w : _132;
    uint _136 = xe_uniform_system_constants.flags & 256u;
    bool _137 = _136 != 0u;
    vec2 _138 = gl_Position.xy * _133;
    bvec2 _139 = bvec2(_137);
    vec2 _140 = mix(gl_Position.xy, _138, _139);
    uint _143 = xe_uniform_system_constants.flags & 512u;
    bool _144 = _143 != 0u;
    float _145 = gl_Position.z * _133;
    float _146 = _144 ? _145 : gl_Position.z;
    vec3 _147 = vec3(_140, _146);
    vec3 _152 = _147 * xe_uniform_system_constants.ndc_scale;
    vec3 _156 = xe_uniform_system_constants.ndc_offset * _133;
    vec3 _157 = _152 + _156;
    vec4 _158 = vec4(_157, _133);
    gl_Position = _158;
}

