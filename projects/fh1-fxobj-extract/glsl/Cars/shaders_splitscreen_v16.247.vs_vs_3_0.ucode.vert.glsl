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
                if (_95 != 0u)
                {
                    uvec4 _100 = _92;
                    _100.x = _95;
                    xe_var_loop_count = _100;
                    ivec4 _111 = _96;
                    _111.x = _96.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[4].x), 16, 8);
                    xe_var_loop_address = _111;
                    _88 = 3118;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_92.yzw, 0u);
                xe_var_loop_address = ivec4(_96.yzw, 0);
                uvec4 _121 = xe_var_loop_count;
                uint _123 = _121.x - 1u;
                ivec4 _124 = xe_var_loop_address;
                if (!((_123 == 0u) || xe_var_predicate))
                {
                    uvec4 _130 = _121;
                    _130.x = _123;
                    xe_var_loop_count = _130;
                    ivec4 _139 = _124;
                    _139.x = _124.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[2].w), 16, 8);
                    xe_var_loop_address = _139;
                    _88 = 264;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_121.yzw, 0u);
                xe_var_loop_address = ivec4(_124.yzw, 0);
                uvec4 _149 = xe_var_loop_count;
                uint _151 = _149.x - 1u;
                ivec4 _152 = xe_var_loop_address;
                if (!((_151 == 0u) || xe_var_predicate))
                {
                    uvec4 _158 = _149;
                    _158.x = _151;
                    xe_var_loop_count = _158;
                    ivec4 _165 = _152;
                    _165.x = _152.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _165;
                    _88 = 44;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_149.yzw, 0u);
                xe_var_loop_address = ivec4(_152.yzw, 0);
                uvec4 _175 = xe_var_loop_count;
                uint _177 = _175.x - 1u;
                ivec4 _178 = xe_var_loop_address;
                if (!((_177 == 0u) || xe_var_predicate))
                {
                    uvec4 _184 = _175;
                    _184.x = _177;
                    xe_var_loop_count = _184;
                    ivec4 _191 = _178;
                    _191.x = _178.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _191;
                    _88 = 512;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_175.yzw, 0u);
                xe_var_loop_address = ivec4(_178.yzw, 0);
                uvec4 _201 = xe_var_loop_count;
                uint _203 = _201.x - 1u;
                ivec4 _204 = xe_var_loop_address;
                if (!((_203 == 0u) || xe_var_predicate))
                {
                    uvec4 _210 = _201;
                    _210.x = _203;
                    xe_var_loop_count = _210;
                    ivec4 _217 = _204;
                    _217.x = _204.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _217;
                    _88 = 259;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_201.yzw, 0u);
                xe_var_loop_address = ivec4(_204.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _232 = xe_uniform_system_constants.flags & 1024u;
    bool _233 = _232 != 0u;
    float _234 = 1.0 / gl_Position.w;
    float _235 = _233 ? gl_Position.w : _234;
    uint _238 = xe_uniform_system_constants.flags & 256u;
    bool _239 = _238 != 0u;
    vec2 _240 = gl_Position.xy * _235;
    bvec2 _241 = bvec2(_239);
    vec2 _242 = mix(gl_Position.xy, _240, _241);
    uint _245 = xe_uniform_system_constants.flags & 512u;
    bool _246 = _245 != 0u;
    float _247 = gl_Position.z * _235;
    float _248 = _246 ? _247 : gl_Position.z;
    vec3 _249 = vec3(_242, _248);
    vec3 _254 = _249 * xe_uniform_system_constants.ndc_scale;
    vec3 _258 = xe_uniform_system_constants.ndc_offset * _235;
    vec3 _259 = _254 + _258;
    vec4 _260 = vec4(_259, _235);
    gl_Position = _260;
}

