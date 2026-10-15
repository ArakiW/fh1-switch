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
    uint _184 = uint(gl_VertexIndex);
    uint _188 = (_184 != xe_uniform_system_constants.line_loop_closing_index) ? _184 : 0u;
    bool _195 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _204;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _195)
    {
        _204 = ((_188 >> 8u) & 16711935u) | ((_188 & 16711935u) << 8u);
    }
    else
    {
        _204 = _188;
    }
    uint _212;
    if (_195 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _212 = bitfieldInsert(_204 >> 16u, _204, 16, 16);
    }
    else
    {
        _212 = _204;
    }
    xe_var_registers[0].x = float(clamp((_212 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _231;
    int _232 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_232)
        {
            case 0:
            {
                uint _238 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_238, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_238 == 0u)
                {
                    _231 = 203;
                    _232 = _231;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].y;
                    int _272 = xe_var_loop_address.x + 34;
                    float _276 = abs(xe_uniform_float_constants.float_constants[155].x);
                    vec4 _283 = xe_var_registers[xe_var_loop_address.x];
                    float _285 = abs(_283.y);
                    float _287 = abs(_283.w);
                    float _289 = (_285 >= _287) ? _285 : _287;
                    xe_var_previous_scalar = _289;
                    int _292 = xe_var_loop_address.x + 35;
                    vec4 _294 = xe_var_registers[_292];
                    _294.x = (_276 < xe_var_registers[_272].z) ? _276 : xe_var_registers[_272].z;
                    xe_var_registers[_292] = _294;
                    float _497 = isnan(0.0) ? _289 : (isnan(_289) ? 0.0 : max(_289, 0.0));
                    float _297 = isnan(1.0) ? _497 : (isnan(_497) ? 1.0 : min(_497, 1.0));
                    vec4 _298 = xe_var_registers[44];
                    _298.y = _297;
                    _298.z = _297;
                    xe_var_registers[44] = _298;
                    float _308 = -abs(xe_uniform_float_constants.float_constants[xe_var_address_register + 136].x);
                    xe_var_previous_scalar = _308 + _308;
                }
                uint _313 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_313, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_313 == 0u)
                {
                    _231 = 3211;
                    _232 = _231;
                    continue;
                }
                uvec4 _327 = xe_var_loop_count;
                uint _329 = _327.x - 1u;
                ivec4 _330 = xe_var_loop_address;
                if (_329 != 0u)
                {
                    uvec4 _334 = _327;
                    _334.x = _329;
                    xe_var_loop_count = _334;
                    ivec4 _341 = _330;
                    _341.x = _330.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _341;
                    _231 = 7087;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_327.yzw, 0u);
                xe_var_loop_address = ivec4(_330.yzw, 0);
                uvec4 _351 = xe_var_loop_count;
                uint _353 = _351.x - 1u;
                ivec4 _354 = xe_var_loop_address;
                if (_353 != 0u)
                {
                    uvec4 _358 = _351;
                    _358.x = _353;
                    xe_var_loop_count = _358;
                    ivec4 _365 = _354;
                    _365.x = _354.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _365;
                    _231 = 3298;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_351.yzw, 0u);
                xe_var_loop_address = ivec4(_354.yzw, 0);
                uint _378 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_378, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_378 == 0u)
                {
                    _231 = 1163;
                    _232 = _231;
                    continue;
                }
                uvec4 _394 = xe_var_loop_count;
                uint _396 = _394.x - 1u;
                ivec4 _397 = xe_var_loop_address;
                if (_396 != 0u)
                {
                    uvec4 _401 = _394;
                    _401.x = _396;
                    xe_var_loop_count = _401;
                    ivec4 _408 = _397;
                    _408.x = _397.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _408;
                    _231 = 4592;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_394.yzw, 0u);
                xe_var_loop_address = ivec4(_397.yzw, 0);
                uvec4 _418 = xe_var_loop_count;
                uint _420 = _418.x - 1u;
                ivec4 _421 = xe_var_loop_address;
                if (_420 != 0u)
                {
                    uvec4 _425 = _418;
                    _425.x = _420;
                    xe_var_loop_count = _425;
                    ivec4 _432 = _421;
                    _432.x = _421.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _432;
                    _231 = 3247;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_418.yzw, 0u);
                xe_var_loop_address = ivec4(_421.yzw, 0);
                uvec4 _442 = xe_var_loop_count;
                uint _444 = _442.x - 1u;
                ivec4 _445 = xe_var_loop_address;
                if (_444 != 0u)
                {
                    uvec4 _449 = _442;
                    _449.x = _444;
                    xe_var_loop_count = _449;
                    ivec4 _456 = _445;
                    _456.x = _445.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _456;
                    _231 = 3312;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_442.yzw, 0u);
                xe_var_loop_address = ivec4(_445.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _471 = xe_uniform_system_constants.flags & 1024u;
    bool _472 = _471 != 0u;
    float _473 = 1.0 / gl_Position.w;
    float _474 = _472 ? gl_Position.w : _473;
    uint _476 = xe_uniform_system_constants.flags & 256u;
    bool _477 = _476 != 0u;
    vec2 _478 = gl_Position.xy * _474;
    bvec2 _479 = bvec2(_477);
    vec2 _480 = mix(gl_Position.xy, _478, _479);
    uint _483 = xe_uniform_system_constants.flags & 512u;
    bool _484 = _483 != 0u;
    float _485 = gl_Position.z * _474;
    float _486 = _484 ? _485 : gl_Position.z;
    vec3 _487 = vec3(_480, _486);
    vec3 _491 = _487 * xe_uniform_system_constants.ndc_scale;
    vec3 _494 = xe_uniform_system_constants.ndc_offset * _474;
    vec3 _495 = _491 + _494;
    vec4 _496 = vec4(_495, _474);
    gl_Position = _496;
}

