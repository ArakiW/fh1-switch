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
            }
            case 1:
            {
                uvec4 _93 = xe_var_loop_count;
                uint _96 = _93.x - 1u;
                ivec4 _97 = xe_var_loop_address;
                if (_96 != 0u)
                {
                    uvec4 _101 = _93;
                    _101.x = _96;
                    xe_var_loop_count = _101;
                    ivec4 _111 = _97;
                    _111.x = _97.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _111;
                    _88 = 257;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_93.yzw, 0u);
                xe_var_loop_address = ivec4(_97.yzw, 0);
                uvec4 _121 = xe_var_loop_count;
                uint _123 = _121.x - 1u;
                ivec4 _124 = xe_var_loop_address;
                if (_123 != 0u)
                {
                    uvec4 _128 = _121;
                    _128.x = _123;
                    xe_var_loop_count = _128;
                    ivec4 _136 = _124;
                    _136.x = _124.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].z), 16, 8);
                    xe_var_loop_address = _136;
                    _88 = 1;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_121.yzw, 0u);
                xe_var_loop_address = ivec4(_124.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _150 = xe_uniform_system_constants.flags & 1024u;
    bool _151 = _150 != 0u;
    float _152 = 1.0 / gl_Position.w;
    float _153 = _151 ? gl_Position.w : _152;
    uint _156 = xe_uniform_system_constants.flags & 256u;
    bool _157 = _156 != 0u;
    vec2 _158 = gl_Position.xy * _153;
    bvec2 _159 = bvec2(_157);
    vec2 _160 = mix(gl_Position.xy, _158, _159);
    uint _163 = xe_uniform_system_constants.flags & 512u;
    bool _164 = _163 != 0u;
    float _165 = gl_Position.z * _153;
    float _166 = _164 ? _165 : gl_Position.z;
    vec3 _167 = vec3(_160, _166);
    vec3 _172 = _167 * xe_uniform_system_constants.ndc_scale;
    vec3 _176 = xe_uniform_system_constants.ndc_offset * _153;
    vec3 _177 = _172 + _176;
    vec4 _178 = vec4(_177, _153);
    gl_Position = _178;
}

