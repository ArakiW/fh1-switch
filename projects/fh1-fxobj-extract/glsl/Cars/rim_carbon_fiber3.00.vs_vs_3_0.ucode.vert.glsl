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
    int _88;
    int _89 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_89)
        {
            case 0:
            {
                uvec4 _92 = xe_var_loop_count;
                uint _95 = _92.x - 1u;
                ivec4 _96 = xe_var_loop_address;
                if ((_95 != 0u) && xe_var_predicate)
                {
                    uvec4 _102 = _92;
                    _102.x = _95;
                    xe_var_loop_count = _102;
                    ivec4 _113 = _96;
                    _113.x = _96.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].x), 16, 8);
                    xe_var_loop_address = _113;
                    _88 = 197;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_92.yzw, 0u);
                xe_var_loop_address = ivec4(_96.yzw, 0);
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].z & 1u) != 0u)
                {
                    break;
                }
                uvec4 _130 = xe_var_loop_count;
                uint _132 = _130.x - 1u;
                ivec4 _133 = xe_var_loop_address;
                if ((_132 != 0u) && xe_var_predicate)
                {
                    uvec4 _139 = _130;
                    _139.x = _132;
                    xe_var_loop_count = _139;
                    ivec4 _146 = _133;
                    _146.x = _133.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].z), 16, 8);
                    xe_var_loop_address = _146;
                    _88 = 0;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_130.yzw, 0u);
                xe_var_loop_address = ivec4(_133.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _160 = xe_uniform_system_constants.flags & 1024u;
    bool _161 = _160 != 0u;
    float _162 = 1.0 / gl_Position.w;
    float _163 = _161 ? gl_Position.w : _162;
    uint _166 = xe_uniform_system_constants.flags & 256u;
    bool _167 = _166 != 0u;
    vec2 _168 = gl_Position.xy * _163;
    bvec2 _169 = bvec2(_167);
    vec2 _170 = mix(gl_Position.xy, _168, _169);
    uint _173 = xe_uniform_system_constants.flags & 512u;
    bool _174 = _173 != 0u;
    float _175 = gl_Position.z * _163;
    float _176 = _174 ? _175 : gl_Position.z;
    vec3 _177 = vec3(_170, _176);
    vec3 _182 = _177 * xe_uniform_system_constants.ndc_scale;
    vec3 _186 = xe_uniform_system_constants.ndc_offset * _163;
    vec3 _187 = _182 + _186;
    vec4 _188 = vec4(_187, _163);
    gl_Position = _188;
}

