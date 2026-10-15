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
    vec4 float_constants[4];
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
    vec4 xe_var_registers[45];
    xe_var_registers[0] = vec4(0.0);
    xe_var_registers[1] = vec4(0.0);
    xe_var_registers[2] = vec4(0.0);
    xe_var_registers[3] = vec4(0.0);
    xe_var_registers[4] = vec4(0.0);
    xe_var_registers[5] = vec4(0.0);
    xe_var_registers[6] = vec4(0.0);
    xe_var_registers[7] = vec4(0.0);
    xe_var_registers[8] = vec4(0.0);
    xe_var_registers[9] = vec4(0.0);
    xe_var_registers[10] = vec4(0.0);
    xe_var_registers[11] = vec4(0.0);
    xe_var_registers[12] = vec4(0.0);
    xe_var_registers[13] = vec4(0.0);
    xe_var_registers[14] = vec4(0.0);
    xe_var_registers[15] = vec4(0.0);
    xe_var_registers[16] = vec4(0.0);
    xe_var_registers[17] = vec4(0.0);
    xe_var_registers[18] = vec4(0.0);
    xe_var_registers[19] = vec4(0.0);
    xe_var_registers[20] = vec4(0.0);
    xe_var_registers[21] = vec4(0.0);
    xe_var_registers[22] = vec4(0.0);
    xe_var_registers[23] = vec4(0.0);
    xe_var_registers[24] = vec4(0.0);
    xe_var_registers[25] = vec4(0.0);
    xe_var_registers[26] = vec4(0.0);
    xe_var_registers[27] = vec4(0.0);
    xe_var_registers[28] = vec4(0.0);
    xe_var_registers[29] = vec4(0.0);
    xe_var_registers[30] = vec4(0.0);
    xe_var_registers[31] = vec4(0.0);
    xe_var_registers[32] = vec4(0.0);
    xe_var_registers[33] = vec4(0.0);
    xe_var_registers[34] = vec4(0.0);
    xe_var_registers[35] = vec4(0.0);
    xe_var_registers[36] = vec4(0.0);
    xe_var_registers[37] = vec4(0.0);
    xe_var_registers[38] = vec4(0.0);
    xe_var_registers[39] = vec4(0.0);
    xe_var_registers[40] = vec4(0.0);
    xe_var_registers[41] = vec4(0.0);
    xe_var_registers[42] = vec4(0.0);
    xe_var_registers[43] = vec4(0.0);
    xe_var_registers[44] = vec4(0.0);
    uint _183 = uint(gl_VertexIndex);
    uint _187 = (_183 != xe_uniform_system_constants.line_loop_closing_index) ? _183 : 0u;
    bool _194 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _203;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _194)
    {
        _203 = ((_187 >> 8u) & 16711935u) | ((_187 & 16711935u) << 8u);
    }
    else
    {
        _203 = _187;
    }
    uint _211;
    if (_194 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _211 = bitfieldInsert(_203 >> 16u, _203, 16, 16);
    }
    else
    {
        _211 = _203;
    }
    xe_var_registers[0].x = float(clamp((_211 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _230;
    int _231 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_231)
        {
            case 0:
            {
                uint _237 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_237, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_237 == 0u)
                {
                    _230 = 203;
                    _231 = _230;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].y;
                    vec2 _271 = abs(xe_uniform_float_constants.float_constants[2].xw);
                    vec2 _274 = abs(xe_uniform_float_constants.float_constants[1].zx);
                    xe_var_predicate = (_271.y == 0.0) && (_274.y > 0.0);
                    float _279 = _271.x;
                    float _290 = abs(xe_uniform_float_constants.float_constants[3].y);
                    float _292 = abs(xe_uniform_float_constants.float_constants[3].w);
                    float _294 = (_290 >= _292) ? _290 : _292;
                    xe_var_previous_scalar = _294;
                    int _297 = xe_var_loop_address.x + 35;
                    vec4 _299 = xe_var_registers[_297];
                    _299.x = (((_279 == 0.0) && (_274.x > 0.0)) ? (-1.0) : _279) + 1.0;
                    xe_var_registers[_297] = _299;
                    float _501 = isnan(0.0) ? _294 : (isnan(_294) ? 0.0 : max(_294, 0.0));
                    float _302 = isnan(1.0) ? _501 : (isnan(_501) ? 1.0 : min(_501, 1.0));
                    vec4 _303 = xe_var_registers[44];
                    _303.y = _302;
                    _303.z = _302;
                    xe_var_registers[44] = _303;
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].x);
                }
                uint _316 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_316, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_316 == 0u)
                {
                    _230 = 3211;
                    _231 = _230;
                    continue;
                }
                uvec4 _330 = xe_var_loop_count;
                uint _332 = _330.x - 1u;
                ivec4 _333 = xe_var_loop_address;
                if (_332 != 0u)
                {
                    uvec4 _337 = _330;
                    _337.x = _332;
                    xe_var_loop_count = _337;
                    ivec4 _344 = _333;
                    _344.x = _333.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _344;
                    _230 = 7087;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_330.yzw, 0u);
                xe_var_loop_address = ivec4(_333.yzw, 0);
                uvec4 _354 = xe_var_loop_count;
                uint _356 = _354.x - 1u;
                ivec4 _357 = xe_var_loop_address;
                if (_356 != 0u)
                {
                    uvec4 _361 = _354;
                    _361.x = _356;
                    xe_var_loop_count = _361;
                    ivec4 _368 = _357;
                    _368.x = _357.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _368;
                    _230 = 3298;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_354.yzw, 0u);
                xe_var_loop_address = ivec4(_357.yzw, 0);
                uint _381 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_381, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_381 == 0u)
                {
                    _230 = 1163;
                    _231 = _230;
                    continue;
                }
                uvec4 _397 = xe_var_loop_count;
                uint _399 = _397.x - 1u;
                ivec4 _400 = xe_var_loop_address;
                if (_399 != 0u)
                {
                    uvec4 _404 = _397;
                    _404.x = _399;
                    xe_var_loop_count = _404;
                    ivec4 _411 = _400;
                    _411.x = _400.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _411;
                    _230 = 4592;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_397.yzw, 0u);
                xe_var_loop_address = ivec4(_400.yzw, 0);
                uvec4 _421 = xe_var_loop_count;
                uint _423 = _421.x - 1u;
                ivec4 _424 = xe_var_loop_address;
                if (_423 != 0u)
                {
                    uvec4 _428 = _421;
                    _428.x = _423;
                    xe_var_loop_count = _428;
                    ivec4 _435 = _424;
                    _435.x = _424.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _435;
                    _230 = 3247;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_421.yzw, 0u);
                xe_var_loop_address = ivec4(_424.yzw, 0);
                uvec4 _445 = xe_var_loop_count;
                uint _447 = _445.x - 1u;
                ivec4 _448 = xe_var_loop_address;
                if (_447 != 0u)
                {
                    uvec4 _452 = _445;
                    _452.x = _447;
                    xe_var_loop_count = _452;
                    ivec4 _459 = _448;
                    _459.x = _448.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _459;
                    _230 = 3312;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_445.yzw, 0u);
                xe_var_loop_address = ivec4(_448.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _474 = xe_uniform_system_constants.flags & 1024u;
    bool _475 = _474 != 0u;
    float _476 = 1.0 / gl_Position.w;
    float _477 = _475 ? gl_Position.w : _476;
    uint _480 = xe_uniform_system_constants.flags & 256u;
    bool _481 = _480 != 0u;
    vec2 _482 = gl_Position.xy * _477;
    bvec2 _483 = bvec2(_481);
    vec2 _484 = mix(gl_Position.xy, _482, _483);
    uint _487 = xe_uniform_system_constants.flags & 512u;
    bool _488 = _487 != 0u;
    float _489 = gl_Position.z * _477;
    float _490 = _488 ? _489 : gl_Position.z;
    vec3 _491 = vec3(_484, _490);
    vec3 _495 = _491 * xe_uniform_system_constants.ndc_scale;
    vec3 _498 = xe_uniform_system_constants.ndc_offset * _477;
    vec3 _499 = _495 + _498;
    vec4 _500 = vec4(_499, _477);
    gl_Position = _500;
}

