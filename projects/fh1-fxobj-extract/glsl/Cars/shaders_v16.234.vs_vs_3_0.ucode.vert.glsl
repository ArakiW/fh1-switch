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
                    if (!xe_var_predicate)
                    {
                        xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[35].z) + (-xe_uniform_float_constants.float_constants[35].x);
                    }
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[48].w + xe_uniform_float_constants.float_constants[48].x;
                    if (!xe_var_predicate)
                    {
                        int _149 = xe_var_address_register + 40;
                        xe_var_previous_scalar = xe_uniform_float_constants.float_constants[_149].w + xe_uniform_float_constants.float_constants[_149].z;
                    }
                }
                uint _158 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_158, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_158 == 0u)
                {
                    _93 = 3211;
                    _94 = _93;
                    continue;
                }
                uvec4 _172 = xe_var_loop_count;
                uint _175 = _172.x - 1u;
                ivec4 _176 = xe_var_loop_address;
                if (_175 != 0u)
                {
                    uvec4 _180 = _172;
                    _180.x = _175;
                    xe_var_loop_count = _180;
                    ivec4 _188 = _176;
                    _188.x = _176.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _188;
                    _93 = 7087;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_172.yzw, 0u);
                xe_var_loop_address = ivec4(_176.yzw, 0);
                uvec4 _198 = xe_var_loop_count;
                uint _200 = _198.x - 1u;
                ivec4 _201 = xe_var_loop_address;
                if (_200 != 0u)
                {
                    uvec4 _205 = _198;
                    _205.x = _200;
                    xe_var_loop_count = _205;
                    ivec4 _212 = _201;
                    _212.x = _201.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _212;
                    _93 = 3298;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_198.yzw, 0u);
                xe_var_loop_address = ivec4(_201.yzw, 0);
                uint _225 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_225, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_225 == 0u)
                {
                    _93 = 1163;
                    _94 = _93;
                    continue;
                }
                uvec4 _241 = xe_var_loop_count;
                uint _243 = _241.x - 1u;
                ivec4 _244 = xe_var_loop_address;
                if (_243 != 0u)
                {
                    uvec4 _248 = _241;
                    _248.x = _243;
                    xe_var_loop_count = _248;
                    ivec4 _255 = _244;
                    _255.x = _244.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _255;
                    _93 = 4592;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_241.yzw, 0u);
                xe_var_loop_address = ivec4(_244.yzw, 0);
                uvec4 _265 = xe_var_loop_count;
                uint _267 = _265.x - 1u;
                ivec4 _268 = xe_var_loop_address;
                if (_267 != 0u)
                {
                    uvec4 _272 = _265;
                    _272.x = _267;
                    xe_var_loop_count = _272;
                    ivec4 _279 = _268;
                    _279.x = _268.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _279;
                    _93 = 3247;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_265.yzw, 0u);
                xe_var_loop_address = ivec4(_268.yzw, 0);
                uvec4 _289 = xe_var_loop_count;
                uint _291 = _289.x - 1u;
                ivec4 _292 = xe_var_loop_address;
                if (_291 != 0u)
                {
                    uvec4 _296 = _289;
                    _296.x = _291;
                    xe_var_loop_count = _296;
                    ivec4 _303 = _292;
                    _303.x = _292.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _303;
                    _93 = 3312;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_289.yzw, 0u);
                xe_var_loop_address = ivec4(_292.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _318 = xe_uniform_system_constants.flags & 1024u;
    bool _319 = _318 != 0u;
    float _320 = 1.0 / gl_Position.w;
    float _321 = _319 ? gl_Position.w : _320;
    uint _323 = xe_uniform_system_constants.flags & 256u;
    bool _324 = _323 != 0u;
    vec2 _325 = gl_Position.xy * _321;
    bvec2 _326 = bvec2(_324);
    vec2 _327 = mix(gl_Position.xy, _325, _326);
    uint _330 = xe_uniform_system_constants.flags & 512u;
    bool _331 = _330 != 0u;
    float _332 = gl_Position.z * _321;
    float _333 = _331 ? _332 : gl_Position.z;
    vec3 _334 = vec3(_327, _333);
    vec3 _339 = _334 * xe_uniform_system_constants.ndc_scale;
    vec3 _343 = xe_uniform_system_constants.ndc_offset * _321;
    vec3 _344 = _339 + _343;
    vec4 _345 = vec4(_344, _321);
    gl_Position = _345;
}

