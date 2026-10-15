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
    int _93;
    int _94 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_94)
        {
            case 0:
            {
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].x);
                    xe_var_predicate = (xe_uniform_float_constants.float_constants[97].w == 0.0) && (xe_uniform_float_constants.float_constants[45].w > 0.0);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[16].w + xe_uniform_float_constants.float_constants[16].x;
                    int _133 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_133].y)) + (-abs(xe_uniform_float_constants.float_constants[_133].x));
                }
                uint _147 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_147, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_147 == 0u)
                {
                    _93 = 7371;
                    _94 = _93;
                    continue;
                }
                break;
            }
        }
        break;
    }
    uint _166 = xe_uniform_system_constants.flags & 1024u;
    bool _167 = _166 != 0u;
    float _168 = 1.0 / gl_Position.w;
    float _169 = _167 ? gl_Position.w : _168;
    uint _171 = xe_uniform_system_constants.flags & 256u;
    bool _172 = _171 != 0u;
    vec2 _173 = gl_Position.xy * _169;
    bvec2 _174 = bvec2(_172);
    vec2 _175 = mix(gl_Position.xy, _173, _174);
    uint _178 = xe_uniform_system_constants.flags & 512u;
    bool _179 = _178 != 0u;
    float _180 = gl_Position.z * _169;
    float _181 = _179 ? _180 : gl_Position.z;
    vec3 _182 = vec3(_175, _181);
    vec3 _187 = _182 * xe_uniform_system_constants.ndc_scale;
    vec3 _191 = xe_uniform_system_constants.ndc_offset * _169;
    vec3 _192 = _187 + _191;
    vec4 _193 = vec4(_192, _169);
    gl_Position = _193;
}

