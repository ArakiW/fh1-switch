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
            }
            case 3:
            {
                uvec4 _98 = xe_var_loop_count;
                uint _100 = _98.x - 1u;
                ivec4 _101 = xe_var_loop_address;
                if (_100 != 0u)
                {
                    uvec4 _105 = _98;
                    _105.x = _100;
                    xe_var_loop_count = _105;
                    ivec4 _116 = _101;
                    _116.x = _101.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[4].x), 16, 8);
                    xe_var_loop_address = _116;
                    _93 = 3;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_98.yzw, 0u);
                xe_var_loop_address = ivec4(_101.yzw, 0);
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                uvec4 _137 = xe_var_loop_count;
                uint _139 = _137.x - 1u;
                ivec4 _140 = xe_var_loop_address;
                if (_139 != 0u)
                {
                    uvec4 _144 = _137;
                    _144.x = _139;
                    xe_var_loop_count = _144;
                    ivec4 _151 = _140;
                    _151.x = _140.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _151;
                    _93 = 1280;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_137.yzw, 0u);
                xe_var_loop_address = ivec4(_140.yzw, 0);
                uvec4 _161 = xe_var_loop_count;
                uint _163 = _161.x - 1u;
                ivec4 _164 = xe_var_loop_address;
                if (_163 != 0u)
                {
                    uvec4 _168 = _161;
                    _168.x = _163;
                    xe_var_loop_count = _168;
                    ivec4 _176 = _164;
                    _176.x = _164.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[6].w), 16, 8);
                    xe_var_loop_address = _176;
                    _93 = 2816;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_161.yzw, 0u);
                xe_var_loop_address = ivec4(_164.yzw, 0);
                uvec4 _186 = xe_var_loop_count;
                uint _188 = _186.x - 1u;
                ivec4 _189 = xe_var_loop_address;
                if (_188 != 0u)
                {
                    uvec4 _193 = _186;
                    _193.x = _188;
                    xe_var_loop_count = _193;
                    ivec4 _200 = _189;
                    _200.x = _189.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[4].x), 16, 8);
                    xe_var_loop_address = _200;
                    _93 = 7936;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_186.yzw, 0u);
                xe_var_loop_address = ivec4(_189.yzw, 0);
                uvec4 _210 = xe_var_loop_count;
                uint _212 = _210.x - 1u;
                ivec4 _213 = xe_var_loop_address;
                if (_212 != 0u)
                {
                    uvec4 _217 = _210;
                    _217.x = _212;
                    xe_var_loop_count = _217;
                    ivec4 _224 = _213;
                    _224.x = _213.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _224;
                    _93 = 1024;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_210.yzw, 0u);
                xe_var_loop_address = ivec4(_213.yzw, 0);
                uvec4 _234 = xe_var_loop_count;
                uint _236 = _234.x - 1u;
                ivec4 _237 = xe_var_loop_address;
                if ((_236 != 0u) && xe_var_predicate)
                {
                    uvec4 _243 = _234;
                    _243.x = _236;
                    xe_var_loop_count = _243;
                    ivec4 _250 = _237;
                    _250.x = _237.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].w), 16, 8);
                    xe_var_loop_address = _250;
                    _93 = 7292;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_234.yzw, 0u);
                xe_var_loop_address = ivec4(_237.yzw, 0);
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 262144u) != 0u)
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    break;
                }
                break;
            }
        }
        break;
    }
    uint _282 = xe_uniform_system_constants.flags & 1024u;
    bool _283 = _282 != 0u;
    float _284 = 1.0 / gl_Position.w;
    float _285 = _283 ? gl_Position.w : _284;
    uint _288 = xe_uniform_system_constants.flags & 256u;
    bool _289 = _288 != 0u;
    vec2 _290 = gl_Position.xy * _285;
    bvec2 _291 = bvec2(_289);
    vec2 _292 = mix(gl_Position.xy, _290, _291);
    uint _295 = xe_uniform_system_constants.flags & 512u;
    bool _296 = _295 != 0u;
    float _297 = gl_Position.z * _285;
    float _298 = _296 ? _297 : gl_Position.z;
    vec3 _299 = vec3(_292, _298);
    vec3 _304 = _299 * xe_uniform_system_constants.ndc_scale;
    vec3 _308 = xe_uniform_system_constants.ndc_offset * _285;
    vec3 _309 = _304 + _308;
    vec4 _310 = vec4(_309, _285);
    gl_Position = _310;
}

