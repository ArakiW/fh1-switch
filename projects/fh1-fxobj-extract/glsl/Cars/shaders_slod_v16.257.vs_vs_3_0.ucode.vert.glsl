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
    vec4 float_constants[6];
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
    vec4 xe_var_registers[50];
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
    uint _193 = uint(gl_VertexIndex);
    uint _197 = (_193 != xe_uniform_system_constants.line_loop_closing_index) ? _193 : 0u;
    bool _204 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _213;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _204)
    {
        _213 = ((_197 >> 8u) & 16711935u) | ((_197 & 16711935u) << 8u);
    }
    else
    {
        _213 = _197;
    }
    uint _221;
    if (_204 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _221 = bitfieldInsert(_213 >> 16u, _213, 16, 16);
    }
    else
    {
        _221 = _213;
    }
    xe_var_registers[0].x = float(clamp((_221 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _240;
    int _241 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_241)
        {
            case 0:
            {
                uvec4 _244 = xe_var_loop_count;
                uint _246 = _244.x - 1u;
                ivec4 _247 = xe_var_loop_address;
                if (_246 != 0u)
                {
                    uvec4 _251 = _244;
                    _251.x = _246;
                    xe_var_loop_count = _251;
                    ivec4 _258 = _247;
                    _258.x = _247.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _258;
                    _240 = 0;
                    _241 = _240;
                    continue;
                }
                xe_var_loop_count = uvec4(_244.yzw, 0u);
                xe_var_loop_address = ivec4(_247.yzw, 0);
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].y & 32768u) != 0u)
                {
                    _240 = 512;
                    _241 = _240;
                    continue;
                }
                if (!xe_var_predicate)
                {
                    float _285 = -xe_var_registers[xe_var_loop_address.x + 51].w;
                    xe_var_previous_scalar = _285 + _285;
                    bool _293 = xe_var_registers[xe_var_loop_address.x + 37].x != 0.0;
                    xe_var_predicate = _293;
                    float _294 = _293 ? 0.0 : 1.0;
                    xe_var_previous_scalar = _294;
                    int _297 = xe_var_loop_address.x + 39;
                    vec4 _299 = xe_var_registers[_297];
                    _299.y = _294;
                    xe_var_registers[_297] = _299;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 256u) != 0u))
                {
                    _240 = 0;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 2147483648u) != 0u))
                {
                    _240 = 3584;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 1048576u) != 0u))
                {
                    _240 = 256;
                    _241 = _240;
                    continue;
                }
                xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].x);
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    float _348 = floor(xe_uniform_float_constants.float_constants[0].y);
                    float _613 = isnan(-256.0) ? _348 : (isnan(_348) ? (-256.0) : max(_348, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _613 : (isnan(_613) ? 255.0 : min(_613, 255.0)));
                    xe_var_previous_scalar = (xe_uniform_float_constants.float_constants[0].y >= xe_uniform_float_constants.float_constants[0].x) ? xe_uniform_float_constants.float_constants[0].y : xe_uniform_float_constants.float_constants[0].x;
                    break;
                }
                uvec4 _355 = xe_var_loop_count;
                uint _357 = _355.x - 1u;
                ivec4 _358 = xe_var_loop_address;
                if ((_357 != 0u) && xe_var_predicate)
                {
                    uvec4 _364 = _355;
                    _364.x = _357;
                    xe_var_loop_count = _364;
                    ivec4 _371 = _358;
                    _371.x = _358.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[6].w), 16, 8);
                    xe_var_loop_address = _371;
                    _240 = 256;
                    _241 = _240;
                    continue;
                }
                xe_var_loop_count = uvec4(_355.yzw, 0u);
                xe_var_loop_address = ivec4(_358.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 65536u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 1024u) != 0u)
                {
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 1024u) != 0u)
                {
                    vec2 _414 = abs(xe_uniform_float_constants.float_constants[0].xw) + abs(xe_uniform_float_constants.float_constants[1].zx);
                    float _419 = 1.0 / abs(xe_uniform_float_constants.float_constants[3].y);
                    float _422 = (_419 == uintBitsToFloat(0x7f800000u /* inf */)) ? 0.0 : _419;
                    float _427 = uintBitsToFloat((_422 == uintBitsToFloat(0xff800000u /* -inf */)) ? 2147483648u : floatBitsToUint(_422));
                    xe_var_previous_scalar = _427;
                    int _430 = xe_var_loop_address.x + 34;
                    vec2 _624 = mix(mix(max(_414, vec2(0.0)), vec2(0.0), isnan(_414)), _414, isnan(vec2(0.0)));
                    vec2 _432 = mix(mix(min(_624, vec2(1.0)), vec2(1.0), isnan(_624)), _624, isnan(vec2(1.0)));
                    xe_var_registers[_430] = vec4(_432.x, xe_var_registers[_430].y, xe_var_registers[_430].z, _432.y);
                    float _635 = isnan(0.0) ? _427 : (isnan(_427) ? 0.0 : max(_427, 0.0));
                    vec4 _437 = xe_var_registers[49];
                    _437.y = isnan(1.0) ? _635 : (isnan(_635) ? 1.0 : min(_635, 1.0));
                    xe_var_registers[49] = _437;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].z + xe_uniform_float_constants.float_constants[0].y;
                    vec4 _450 = mix(xe_var_registers[20].zyxx, xe_uniform_float_constants.float_constants[5], lessThan(xe_uniform_float_constants.float_constants[5], xe_var_registers[20].zyxx));
                    vec4 _452 = xe_var_registers[16];
                    float _454 = abs(_452.y);
                    float _456 = abs(_452.x);
                    float _457 = floor(_454);
                    float _646 = isnan(-256.0) ? _457 : (isnan(_457) ? (-256.0) : max(_457, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _646 : (isnan(_646) ? 255.0 : min(_646, 255.0)));
                    float _461 = (_454 >= _456) ? _454 : _456;
                    xe_var_previous_scalar = _461;
                    vec4 _657 = mix(mix(max(_450, vec4(0.0)), vec4(0.0), isnan(_450)), _450, isnan(vec4(0.0)));
                    xe_var_registers[xe_var_loop_address.x + 48] = mix(mix(min(_657, vec4(1.0)), vec4(1.0), isnan(_657)), _657, isnan(vec4(1.0)));
                    float _668 = isnan(0.0) ? _461 : (isnan(_461) ? 0.0 : max(_461, 0.0));
                    float _468 = isnan(1.0) ? _668 : (isnan(_668) ? 1.0 : min(_668, 1.0));
                    vec4 _469 = xe_var_registers[20];
                    _469.y = _468;
                    _469.w = _468;
                    xe_var_registers[20] = _469;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].y & 32768u) != 0u)
                {
                    _240 = 6148;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 16u) != 0u))
                {
                    break;
                }
                uvec4 _485 = xe_var_loop_count;
                uint _487 = _485.x - 1u;
                ivec4 _488 = xe_var_loop_address;
                if ((_487 != 0u) && xe_var_predicate)
                {
                    uvec4 _494 = _485;
                    _494.x = _487;
                    xe_var_loop_count = _494;
                    ivec4 _501 = _488;
                    _501.x = _488.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[3].x), 16, 8);
                    xe_var_loop_address = _501;
                    _240 = 256;
                    _241 = _240;
                    continue;
                }
                xe_var_loop_count = uvec4(_485.yzw, 0u);
                xe_var_loop_address = ivec4(_488.yzw, 0);
                uvec4 _510 = xe_var_loop_count;
                uint _512 = _510.x - 1u;
                ivec4 _513 = xe_var_loop_address;
                if (_512 != 0u)
                {
                    uvec4 _517 = _510;
                    _517.x = _512;
                    xe_var_loop_count = _517;
                    ivec4 _524 = _513;
                    _524.x = _513.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].w), 16, 8);
                    xe_var_loop_address = _524;
                    _240 = 768;
                    _241 = _240;
                    continue;
                }
                xe_var_loop_count = uvec4(_510.yzw, 0u);
                xe_var_loop_address = ivec4(_513.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    _240 = 1798;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 1024u) != 0u)
                {
                    _240 = 1280;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 8192u) != 0u)
                {
                    _240 = 1792;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 16777216u) != 0u))
                {
                    _240 = 1025;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 67108864u) != 0u))
                {
                    _240 = 516;
                    _241 = _240;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u) != 0u))
                {
                    _240 = 1024;
                    _241 = _240;
                    continue;
                }
                break;
            }
        }
        break;
    }
    uint _587 = xe_uniform_system_constants.flags & 1024u;
    bool _588 = _587 != 0u;
    float _589 = 1.0 / gl_Position.w;
    float _590 = _588 ? gl_Position.w : _589;
    uint _592 = xe_uniform_system_constants.flags & 256u;
    bool _593 = _592 != 0u;
    vec2 _594 = gl_Position.xy * _590;
    bvec2 _595 = bvec2(_593);
    vec2 _596 = mix(gl_Position.xy, _594, _595);
    uint _599 = xe_uniform_system_constants.flags & 512u;
    bool _600 = _599 != 0u;
    float _601 = gl_Position.z * _590;
    float _602 = _600 ? _601 : gl_Position.z;
    vec3 _603 = vec3(_596, _602);
    vec3 _607 = _603 * xe_uniform_system_constants.ndc_scale;
    vec3 _610 = xe_uniform_system_constants.ndc_offset * _590;
    vec3 _611 = _607 + _610;
    vec4 _612 = vec4(_611, _590);
    gl_Position = _612;
}

