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
    vec4 float_constants[5];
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
                uint _102 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_102, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_102 == 0u)
                {
                    _93 = 203;
                    _94 = _93;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[2].w + xe_uniform_float_constants.float_constants[2].y;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[3].w + xe_uniform_float_constants.float_constants[3].x;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[4].w + xe_uniform_float_constants.float_constants[4].w;
                }
                uint _146 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_146, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_146 == 0u)
                {
                    _93 = 3211;
                    _94 = _93;
                    continue;
                }
                uvec4 _160 = xe_var_loop_count;
                uint _163 = _160.x - 1u;
                ivec4 _164 = xe_var_loop_address;
                if (_163 != 0u)
                {
                    uvec4 _168 = _160;
                    _168.x = _163;
                    xe_var_loop_count = _168;
                    ivec4 _176 = _164;
                    _176.x = _164.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _176;
                    _93 = 7087;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_160.yzw, 0u);
                xe_var_loop_address = ivec4(_164.yzw, 0);
                uint _189 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_189, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_189 == 0u)
                {
                    _93 = 1163;
                    _94 = _93;
                    continue;
                }
                uvec4 _205 = xe_var_loop_count;
                uint _207 = _205.x - 1u;
                ivec4 _208 = xe_var_loop_address;
                if (_207 != 0u)
                {
                    uvec4 _212 = _205;
                    _212.x = _207;
                    xe_var_loop_count = _212;
                    ivec4 _219 = _208;
                    _219.x = _208.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _219;
                    _93 = 4592;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_205.yzw, 0u);
                xe_var_loop_address = ivec4(_208.yzw, 0);
                uvec4 _229 = xe_var_loop_count;
                uint _231 = _229.x - 1u;
                ivec4 _232 = xe_var_loop_address;
                if (_231 != 0u)
                {
                    uvec4 _236 = _229;
                    _236.x = _231;
                    xe_var_loop_count = _236;
                    ivec4 _243 = _232;
                    _243.x = _232.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _243;
                    _93 = 3247;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_229.yzw, 0u);
                xe_var_loop_address = ivec4(_232.yzw, 0);
                uvec4 _253 = xe_var_loop_count;
                uint _255 = _253.x - 1u;
                ivec4 _256 = xe_var_loop_address;
                if (_255 != 0u)
                {
                    uvec4 _260 = _253;
                    _260.x = _255;
                    xe_var_loop_count = _260;
                    ivec4 _267 = _256;
                    _267.x = _256.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _267;
                    _93 = 3312;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_253.yzw, 0u);
                xe_var_loop_address = ivec4(_256.yzw, 0);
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

