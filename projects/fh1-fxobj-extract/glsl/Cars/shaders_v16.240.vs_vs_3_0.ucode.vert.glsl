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
    vec4 float_constants[3];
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
    vec4 xe_var_registers[49];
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
    uint _192 = uint(gl_VertexIndex);
    uint _196 = (_192 != xe_uniform_system_constants.line_loop_closing_index) ? _192 : 0u;
    bool _203 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _212;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _203)
    {
        _212 = ((_196 >> 8u) & 16711935u) | ((_196 & 16711935u) << 8u);
    }
    else
    {
        _212 = _196;
    }
    uint _219;
    if (_203 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _219 = bitfieldInsert(_212 >> 16u, _212, 16, 16);
    }
    else
    {
        _219 = _212;
    }
    xe_var_registers[0].x = float(clamp((_219 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _238;
    int _239 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_239)
        {
            case 0:
            {
                uint _245 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_245, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_245 == 0u)
                {
                    _238 = 203;
                    _239 = _238;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].y;
                    if (!xe_var_predicate)
                    {
                        float _283 = -xe_var_registers[xe_var_loop_address.x + 46].x;
                        xe_var_previous_scalar = _283 + _283;
                    }
                    int _304 = xe_var_loop_address.x + 31;
                    vec4 _306 = xe_var_registers[_304];
                    float _309 = _306.x - _306.y;
                    xe_var_previous_scalar = _309;
                    xe_var_registers[xe_var_loop_address.x + 50] = mix(xe_var_registers[xe_var_loop_address.x + 31].yzxx, xe_var_registers[xe_var_loop_address.x + 35].xzyx, greaterThan(xe_uniform_float_constants.float_constants[0].wyxx, vec4(0.0)));
                    int _317 = xe_var_loop_address.x + 45;
                    float _511 = isnan(0.0) ? _309 : (isnan(_309) ? 0.0 : max(_309, 0.0));
                    float _319 = isnan(1.0) ? _511 : (isnan(_511) ? 1.0 : min(_511, 1.0));
                    vec4 _320 = xe_var_registers[_317];
                    _320.x = _319;
                    _320.z = _319;
                    xe_var_registers[_317] = _320;
                }
                uint _326 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_326, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_326 == 0u)
                {
                    _238 = 3211;
                    _239 = _238;
                    continue;
                }
                uvec4 _340 = xe_var_loop_count;
                uint _342 = _340.x - 1u;
                ivec4 _343 = xe_var_loop_address;
                if (_342 != 0u)
                {
                    uvec4 _347 = _340;
                    _347.x = _342;
                    xe_var_loop_count = _347;
                    ivec4 _354 = _343;
                    _354.x = _343.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _354;
                    _238 = 7087;
                    _239 = _238;
                    continue;
                }
                xe_var_loop_count = uvec4(_340.yzw, 0u);
                xe_var_loop_address = ivec4(_343.yzw, 0);
                uvec4 _364 = xe_var_loop_count;
                uint _366 = _364.x - 1u;
                ivec4 _367 = xe_var_loop_address;
                if (_366 != 0u)
                {
                    uvec4 _371 = _364;
                    _371.x = _366;
                    xe_var_loop_count = _371;
                    ivec4 _378 = _367;
                    _378.x = _367.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _378;
                    _238 = 3298;
                    _239 = _238;
                    continue;
                }
                xe_var_loop_count = uvec4(_364.yzw, 0u);
                xe_var_loop_address = ivec4(_367.yzw, 0);
                uint _391 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_391, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_391 == 0u)
                {
                    _238 = 1163;
                    _239 = _238;
                    continue;
                }
                uvec4 _407 = xe_var_loop_count;
                uint _409 = _407.x - 1u;
                ivec4 _410 = xe_var_loop_address;
                if (_409 != 0u)
                {
                    uvec4 _414 = _407;
                    _414.x = _409;
                    xe_var_loop_count = _414;
                    ivec4 _421 = _410;
                    _421.x = _410.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _421;
                    _238 = 4592;
                    _239 = _238;
                    continue;
                }
                xe_var_loop_count = uvec4(_407.yzw, 0u);
                xe_var_loop_address = ivec4(_410.yzw, 0);
                uvec4 _431 = xe_var_loop_count;
                uint _433 = _431.x - 1u;
                ivec4 _434 = xe_var_loop_address;
                if (_433 != 0u)
                {
                    uvec4 _438 = _431;
                    _438.x = _433;
                    xe_var_loop_count = _438;
                    ivec4 _445 = _434;
                    _445.x = _434.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _445;
                    _238 = 3247;
                    _239 = _238;
                    continue;
                }
                xe_var_loop_count = uvec4(_431.yzw, 0u);
                xe_var_loop_address = ivec4(_434.yzw, 0);
                uvec4 _455 = xe_var_loop_count;
                uint _457 = _455.x - 1u;
                ivec4 _458 = xe_var_loop_address;
                if (_457 != 0u)
                {
                    uvec4 _462 = _455;
                    _462.x = _457;
                    xe_var_loop_count = _462;
                    ivec4 _469 = _458;
                    _469.x = _458.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _469;
                    _238 = 3312;
                    _239 = _238;
                    continue;
                }
                xe_var_loop_count = uvec4(_455.yzw, 0u);
                xe_var_loop_address = ivec4(_458.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _484 = xe_uniform_system_constants.flags & 1024u;
    bool _485 = _484 != 0u;
    float _486 = 1.0 / gl_Position.w;
    float _487 = _485 ? gl_Position.w : _486;
    uint _490 = xe_uniform_system_constants.flags & 256u;
    bool _491 = _490 != 0u;
    vec2 _492 = gl_Position.xy * _487;
    bvec2 _493 = bvec2(_491);
    vec2 _494 = mix(gl_Position.xy, _492, _493);
    uint _497 = xe_uniform_system_constants.flags & 512u;
    bool _498 = _497 != 0u;
    float _499 = gl_Position.z * _487;
    float _500 = _498 ? _499 : gl_Position.z;
    vec3 _501 = vec3(_494, _500);
    vec3 _505 = _501 * xe_uniform_system_constants.ndc_scale;
    vec3 _508 = xe_uniform_system_constants.ndc_offset * _487;
    vec3 _509 = _505 + _508;
    vec4 _510 = vec4(_509, _487);
    gl_Position = _510;
}

