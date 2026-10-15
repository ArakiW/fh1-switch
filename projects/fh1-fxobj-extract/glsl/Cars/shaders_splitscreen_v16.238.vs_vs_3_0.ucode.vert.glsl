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
    vec4 float_constants[2];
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
    vec4 xe_var_registers[58];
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
    xe_var_registers[45] = vec4(0.0);
    xe_var_registers[46] = vec4(0.0);
    xe_var_registers[47] = vec4(0.0);
    xe_var_registers[48] = vec4(0.0);
    xe_var_registers[49] = vec4(0.0);
    xe_var_registers[50] = vec4(0.0);
    xe_var_registers[51] = vec4(0.0);
    xe_var_registers[52] = vec4(0.0);
    xe_var_registers[53] = vec4(0.0);
    xe_var_registers[54] = vec4(0.0);
    xe_var_registers[55] = vec4(0.0);
    xe_var_registers[56] = vec4(0.0);
    xe_var_registers[57] = vec4(0.0);
    uint _209 = uint(gl_VertexIndex);
    uint _213 = (_209 != xe_uniform_system_constants.line_loop_closing_index) ? _209 : 0u;
    bool _220 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _229;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _220)
    {
        _229 = ((_213 >> 8u) & 16711935u) | ((_213 & 16711935u) << 8u);
    }
    else
    {
        _229 = _213;
    }
    uint _237;
    if (_220 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _237 = bitfieldInsert(_229 >> 16u, _229, 16, 16);
    }
    else
    {
        _237 = _229;
    }
    xe_var_registers[0].x = float(clamp((_237 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _256;
    int _257 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_257)
        {
            case 0:
            {
                uint _263 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_263, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_263 == 0u)
                {
                    _256 = 203;
                    _257 = _256;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    vec2 _295 = abs(xe_uniform_float_constants.float_constants[0].xy);
                    float _297 = _295.x;
                    float _299 = abs(xe_var_registers[0].xy.x);
                    float _304 = _295.y;
                    float _306 = abs(xe_var_registers[0].xy.y);
                    xe_var_predicate = false;
                    xe_var_previous_scalar = 3.4028234663852885981170418348452e+38;
                    int _316 = xe_var_loop_address.x + 34;
                    vec4 _318 = xe_var_registers[_316];
                    _318.z = ((((isnan(_297) ? _299 : (isnan(_299) ? _297 : min(_299, _297))) == 0.0) ? 0.0 : (xe_var_registers[0].xy.x * _297)) + (((isnan(_304) ? _306 : (isnan(_306) ? _304 : min(_306, _304))) == 0.0) ? 0.0 : (xe_var_registers[0].xy.y * _304))) + xe_var_registers[0].x;
                    xe_var_registers[_316] = _318;
                    xe_var_predicate = false;
                    xe_var_previous_scalar = 3.4028234663852885981170418348452e+38;
                    int _336 = xe_var_loop_address.x + 34;
                    vec4 _338 = xe_var_registers[_336];
                    _338.z = float(xe_var_registers[xe_var_loop_address.x + 44].z >= xe_var_registers[xe_var_loop_address.x + 44].z);
                    xe_var_registers[_336] = _338;
                    if (xe_var_predicate)
                    {
                        vec2 _349 = vec2(1.0, -xe_uniform_float_constants.float_constants[1].x);
                        xe_var_predicate = false;
                        xe_var_previous_scalar = 3.4028234663852885981170418348452e+38;
                        xe_var_registers[34] = vec4(_349.x, xe_var_registers[34].y, xe_var_registers[34].z, _349.y);
                        vec4 _354 = xe_var_registers[57];
                        _354.x = 3.4028234663852885981170418348452e+38;
                        _354.y = 3.4028234663852885981170418348452e+38;
                        xe_var_registers[57] = _354;
                    }
                }
                uint _360 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_360, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_360 == 0u)
                {
                    _256 = 3211;
                    _257 = _256;
                    continue;
                }
                uvec4 _374 = xe_var_loop_count;
                uint _376 = _374.x - 1u;
                ivec4 _377 = xe_var_loop_address;
                if (_376 != 0u)
                {
                    uvec4 _381 = _374;
                    _381.x = _376;
                    xe_var_loop_count = _381;
                    ivec4 _388 = _377;
                    _388.x = _377.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _388;
                    _256 = 7087;
                    _257 = _256;
                    continue;
                }
                xe_var_loop_count = uvec4(_374.yzw, 0u);
                xe_var_loop_address = ivec4(_377.yzw, 0);
                uvec4 _398 = xe_var_loop_count;
                uint _400 = _398.x - 1u;
                ivec4 _401 = xe_var_loop_address;
                if (_400 != 0u)
                {
                    uvec4 _405 = _398;
                    _405.x = _400;
                    xe_var_loop_count = _405;
                    ivec4 _412 = _401;
                    _412.x = _401.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _412;
                    _256 = 3298;
                    _257 = _256;
                    continue;
                }
                xe_var_loop_count = uvec4(_398.yzw, 0u);
                xe_var_loop_address = ivec4(_401.yzw, 0);
                uint _425 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_425, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_425 == 0u)
                {
                    _256 = 1163;
                    _257 = _256;
                    continue;
                }
                uvec4 _441 = xe_var_loop_count;
                uint _443 = _441.x - 1u;
                ivec4 _444 = xe_var_loop_address;
                if (_443 != 0u)
                {
                    uvec4 _448 = _441;
                    _448.x = _443;
                    xe_var_loop_count = _448;
                    ivec4 _455 = _444;
                    _455.x = _444.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _455;
                    _256 = 4592;
                    _257 = _256;
                    continue;
                }
                xe_var_loop_count = uvec4(_441.yzw, 0u);
                xe_var_loop_address = ivec4(_444.yzw, 0);
                uvec4 _465 = xe_var_loop_count;
                uint _467 = _465.x - 1u;
                ivec4 _468 = xe_var_loop_address;
                if (_467 != 0u)
                {
                    uvec4 _472 = _465;
                    _472.x = _467;
                    xe_var_loop_count = _472;
                    ivec4 _479 = _468;
                    _479.x = _468.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _479;
                    _256 = 3247;
                    _257 = _256;
                    continue;
                }
                xe_var_loop_count = uvec4(_465.yzw, 0u);
                xe_var_loop_address = ivec4(_468.yzw, 0);
                uvec4 _489 = xe_var_loop_count;
                uint _491 = _489.x - 1u;
                ivec4 _492 = xe_var_loop_address;
                if (_491 != 0u)
                {
                    uvec4 _496 = _489;
                    _496.x = _491;
                    xe_var_loop_count = _496;
                    ivec4 _503 = _492;
                    _503.x = _492.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _503;
                    _256 = 3312;
                    _257 = _256;
                    continue;
                }
                xe_var_loop_count = uvec4(_489.yzw, 0u);
                xe_var_loop_address = ivec4(_492.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _518 = xe_uniform_system_constants.flags & 1024u;
    bool _519 = _518 != 0u;
    float _520 = 1.0 / gl_Position.w;
    float _521 = _519 ? gl_Position.w : _520;
    uint _524 = xe_uniform_system_constants.flags & 256u;
    bool _525 = _524 != 0u;
    vec2 _526 = gl_Position.xy * _521;
    bvec2 _527 = bvec2(_525);
    vec2 _528 = mix(gl_Position.xy, _526, _527);
    uint _531 = xe_uniform_system_constants.flags & 512u;
    bool _532 = _531 != 0u;
    float _533 = gl_Position.z * _521;
    float _534 = _532 ? _533 : gl_Position.z;
    vec3 _535 = vec3(_528, _534);
    vec3 _539 = _535 * xe_uniform_system_constants.ndc_scale;
    vec3 _542 = xe_uniform_system_constants.ndc_offset * _521;
    vec3 _543 = _539 + _542;
    vec4 _544 = vec4(_543, _521);
    gl_Position = _544;
}

