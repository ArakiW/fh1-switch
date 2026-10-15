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
    vec4 float_constants[8];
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

layout(binding = 6) uniform highp sampler xe_sampler0_ppp_a0;
layout(binding = 0) uniform samplertexture2DArray xe_texture0_2d_u;
layout(binding = 1) uniform samplertexture2DArray xe_texture0_2d_s;
layout(binding = 7) uniform highp sampler xe_sampler7_pbf_a0;
layout(binding = 2) uniform samplertexture2DArray xe_texture7_2d_u;
layout(binding = 3) uniform samplertexture2DArray xe_texture7_2d_s;
layout(binding = 8) uniform highp sampler xe_sampler16_pll_a0;
layout(binding = 4) uniform samplertexture2DArray xe_texture16_2d_u;
layout(binding = 5) uniform samplertexture2DArray xe_texture16_2d_s;
layout(binding = 9) uniform highp sampler xe_sampler16_ppl_a0;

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
    vec4 xe_var_registers[46];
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
    uint _185 = uint(gl_VertexIndex);
    uint _189 = (_185 != xe_uniform_system_constants.line_loop_closing_index) ? _185 : 0u;
    bool _196 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _205;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _196)
    {
        _205 = ((_189 >> 8u) & 16711935u) | ((_189 & 16711935u) << 8u);
    }
    else
    {
        _205 = _189;
    }
    uint _213;
    if (_196 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _213 = bitfieldInsert(_205 >> 16u, _205, 16, 16);
    }
    else
    {
        _213 = _205;
    }
    xe_var_registers[0].x = float(clamp((_213 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _233 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_233)
        {
            case 0:
            {
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    float _243 = abs(xe_uniform_float_constants.float_constants[0].y);
                    bool _244 = _243 == 0.0;
                    xe_var_predicate = _244;
                    xe_var_previous_scalar = _244 ? 0.0 : _243;
                    if (!xe_var_predicate)
                    {
                        xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 156);
                        xe_var_registers[0] = vec4(0.0, 1.0, 0.0, 1.0);
                    }
                    uint _287 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
                    bool _288 = _287 == 1u;
                    int _292 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
                    float _300 = (float(bitfieldExtract(_292, int(12u), int(10u))) * 0.03125) + 3.0;
                    vec3 _301 = vec3(xe_var_registers[1].x + (3.50146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
                    vec4 _307;
                    SPIRV_CROSS_BRANCH
                    if (!_288)
                    {
                        _307 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _301, _300);
                    }
                    else
                    {
                        _307 = vec4(0.0);
                    }
                    vec4 _312;
                    SPIRV_CROSS_BRANCH
                    if (_288)
                    {
                        _312 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _301, _300);
                    }
                    else
                    {
                        _312 = vec4(0.0);
                    }
                    float _352;
                    SPIRV_CROSS_BRANCH
                    switch (_287)
                    {
                        case 1u:
                        {
                            _352 = _312.x;
                            break;
                        }
                        case 2u:
                        {
                            _352 = (_307.x * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _776 = isnan(0.0) ? _307.x : (isnan(_307.x) ? 0.0 : max(_307.x, 0.0));
                            float _323 = isnan(1.0) ? _776 : (isnan(_776) ? 1.0 : min(_776, 1.0));
                            bool _325 = _323 >= 0.752941191196441650390625;
                            bool _333 = _323 >= 0.2509804069995880126953125;
                            bool _340 = _323 >= 0.3764705955982208251953125;
                            float _341 = _340 ? (_325 ? 0.0078125 : 0.00390625) : (_333 ? 0.001953125 : 0.0009765625);
                            float _346 = ((_323 * 261120.0) * _341) + (_340 ? (_325 ? (-1024.0) : (-256.0)) : (_333 ? (-64.0) : 0.0));
                            _352 = (_346 + trunc(_346 * _341)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _352 = _307.x;
                            break;
                        }
                    }
                    xe_var_registers[0] = vec4(_352 * ldexp(1.0, bitfieldExtract(_292, int(13u), int(6u))));
                    if (!xe_var_predicate)
                    {
                        xe_var_tfetch_gradients_h = xe_var_registers[58].xxx;
                    }
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[4].w + xe_uniform_float_constants.float_constants[4].x;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    xe_var_registers[16] = vec4(vec2(0.0).x, vec2(0.0).y, xe_var_registers[16].z, vec2(0.0).x);
                    xe_var_registers[32] = vec4(vec2(0.0).x, vec2(0.0).y, vec2(0.0, 1.0).y, vec2(0.0, 1.0).x);
                    uint _409 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].y, int(24u), int(2u));
                    bool _410 = _409 == 1u;
                    uint _412 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].y, int(30u), int(2u));
                    bool _413 = _412 == 1u;
                    int _419 = int(xe_uniform_fetch_constants.fetch_constants[11].z);
                    float _422 = float(bitfieldExtract(_419, int(12u), int(10u))) * 0.03125;
                    vec3 _423 = vec3(xe_var_registers[45].yx.x + (0.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[11].x, int(0u), int(13u)) + 1u)), xe_var_registers[45].yx.y + ((-0.99853515625) / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[11].x, int(13u), int(13u)) + 1u)), 0.0);
                    vec4 _428;
                    SPIRV_CROSS_BRANCH
                    if (!(_410 && _413))
                    {
                        _428 = textureLod(sampler2DArray(xe_texture7_2d_u, xe_sampler7_pbf_a0), _423, _422);
                    }
                    else
                    {
                        _428 = vec4(0.0);
                    }
                    vec4 _433;
                    SPIRV_CROSS_BRANCH
                    if (_410 || _413)
                    {
                        _433 = textureLod(sampler2DArray(xe_texture7_2d_s, xe_sampler7_pbf_a0), _423, _422);
                    }
                    else
                    {
                        _433 = vec4(0.0);
                    }
                    float _459;
                    SPIRV_CROSS_BRANCH
                    switch (_409)
                    {
                        case 1u:
                        {
                            _459 = _433.x;
                            break;
                        }
                        case 2u:
                        {
                            _459 = (_428.x * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _787 = isnan(0.0) ? _428.x : (isnan(_428.x) ? 0.0 : max(_428.x, 0.0));
                            float _442 = isnan(1.0) ? _787 : (isnan(_787) ? 1.0 : min(_787, 1.0));
                            bool _443 = _442 >= 0.752941191196441650390625;
                            bool _446 = _442 >= 0.2509804069995880126953125;
                            bool _449 = _442 >= 0.3764705955982208251953125;
                            float _450 = _449 ? (_443 ? 0.0078125 : 0.00390625) : (_446 ? 0.001953125 : 0.0009765625);
                            float _454 = ((_442 * 261120.0) * _450) + (_449 ? (_443 ? (-1024.0) : (-256.0)) : (_446 ? (-64.0) : 0.0));
                            _459 = (_454 + trunc(_454 * _450)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _459 = _428.x;
                            break;
                        }
                    }
                    float _485;
                    SPIRV_CROSS_BRANCH
                    switch (_412)
                    {
                        case 1u:
                        {
                            _485 = _433.w;
                            break;
                        }
                        case 2u:
                        {
                            _485 = (_428.w * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _798 = isnan(0.0) ? _428.w : (isnan(_428.w) ? 0.0 : max(_428.w, 0.0));
                            float _468 = isnan(1.0) ? _798 : (isnan(_798) ? 1.0 : min(_798, 1.0));
                            bool _469 = _468 >= 0.752941191196441650390625;
                            bool _472 = _468 >= 0.2509804069995880126953125;
                            bool _475 = _468 >= 0.3764705955982208251953125;
                            float _476 = _475 ? (_469 ? 0.0078125 : 0.00390625) : (_472 ? 0.001953125 : 0.0009765625);
                            float _480 = ((_468 * 261120.0) * _476) + (_475 ? (_469 ? (-1024.0) : (-256.0)) : (_472 ? (-64.0) : 0.0));
                            _485 = (_480 + trunc(_480 * _476)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _485 = _428.w;
                            break;
                        }
                    }
                    float _487 = ldexp(1.0, bitfieldExtract(_419, int(13u), int(6u)));
                    vec2 _490 = vec2(_459 * _487, _485 * _487);
                    xe_var_registers[0] = vec4(_490.x, _490.y, vec2(0.0, 1.0).y, _490.y);
                    uint _511 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[1].x, int(0u), int(2u));
                    bool _512 = _511 == 1u;
                    uint _513 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[1].x, int(6u), int(2u));
                    bool _514 = _513 == 1u;
                    int _520 = int(xe_uniform_fetch_constants.fetch_constants[25].x);
                    float _525 = (float(bitfieldExtract(_520, int(12u), int(10u))) * 0.03125) + (-4.0);
                    vec3 _526 = vec3((xe_var_registers[39].x + 0.00146484375) / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[24].z, int(0u), int(24u)) + 1u), 0.0, 0.0);
                    vec4 _531;
                    SPIRV_CROSS_BRANCH
                    if (!(_512 && _514))
                    {
                        _531 = textureLod(sampler2DArray(xe_texture16_2d_u, xe_sampler16_pll_a0), _526, _525);
                    }
                    else
                    {
                        _531 = vec4(0.0);
                    }
                    vec4 _536;
                    SPIRV_CROSS_BRANCH
                    if (_512 || _514)
                    {
                        _536 = textureLod(sampler2DArray(xe_texture16_2d_s, xe_sampler16_pll_a0), _526, _525);
                    }
                    else
                    {
                        _536 = vec4(0.0);
                    }
                    float _562;
                    SPIRV_CROSS_BRANCH
                    switch (_511)
                    {
                        case 1u:
                        {
                            _562 = _536.x;
                            break;
                        }
                        case 2u:
                        {
                            _562 = (_531.x * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _809 = isnan(0.0) ? _531.x : (isnan(_531.x) ? 0.0 : max(_531.x, 0.0));
                            float _545 = isnan(1.0) ? _809 : (isnan(_809) ? 1.0 : min(_809, 1.0));
                            bool _546 = _545 >= 0.752941191196441650390625;
                            bool _549 = _545 >= 0.2509804069995880126953125;
                            bool _552 = _545 >= 0.3764705955982208251953125;
                            float _553 = _552 ? (_546 ? 0.0078125 : 0.00390625) : (_549 ? 0.001953125 : 0.0009765625);
                            float _557 = ((_545 * 261120.0) * _553) + (_552 ? (_546 ? (-1024.0) : (-256.0)) : (_549 ? (-64.0) : 0.0));
                            _562 = (_557 + trunc(_557 * _553)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _562 = _531.x;
                            break;
                        }
                    }
                    float _588;
                    SPIRV_CROSS_BRANCH
                    switch (_513)
                    {
                        case 1u:
                        {
                            _588 = _536.w;
                            break;
                        }
                        case 2u:
                        {
                            _588 = (_531.w * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _820 = isnan(0.0) ? _531.w : (isnan(_531.w) ? 0.0 : max(_531.w, 0.0));
                            float _571 = isnan(1.0) ? _820 : (isnan(_820) ? 1.0 : min(_820, 1.0));
                            bool _572 = _571 >= 0.752941191196441650390625;
                            bool _575 = _571 >= 0.2509804069995880126953125;
                            bool _578 = _571 >= 0.3764705955982208251953125;
                            float _579 = _578 ? (_572 ? 0.0078125 : 0.00390625) : (_575 ? 0.001953125 : 0.0009765625);
                            float _583 = ((_571 * 261120.0) * _579) + (_578 ? (_572 ? (-1024.0) : (-256.0)) : (_575 ? (-64.0) : 0.0));
                            _588 = (_583 + trunc(_583 * _579)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _588 = _531.w;
                            break;
                        }
                    }
                    float _590 = ldexp(1.0, bitfieldExtract(_520, int(13u), int(6u)));
                    vec2 _593 = vec2(_562 * _590, _588 * _590);
                    xe_var_registers[32] = vec4(_593.x, _593.y, vec2(0.0, 1.0).y, _593.y);
                    uint _621 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[1].x, int(0u), int(2u));
                    bool _622 = _621 == 1u;
                    uint _623 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[1].x, int(2u), int(2u));
                    bool _624 = _623 == 1u;
                    int _630 = int(xe_uniform_fetch_constants.fetch_constants[25].x);
                    float _634 = (float(bitfieldExtract(_630, int(12u), int(10u))) * 0.03125) + (-4.0);
                    vec3 _635 = vec3(xe_var_registers[31].yx.x + (6.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[24].z, int(0u), int(13u)) + 1u)), xe_var_registers[31].yx.y + ((-2.49853515625) / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[24].z, int(13u), int(13u)) + 1u)), 0.0);
                    vec4 _640;
                    SPIRV_CROSS_BRANCH
                    if (!(_622 && _624))
                    {
                        _640 = textureLod(sampler2DArray(xe_texture16_2d_u, xe_sampler16_ppl_a0), _635, _634);
                    }
                    else
                    {
                        _640 = vec4(0.0);
                    }
                    vec4 _645;
                    SPIRV_CROSS_BRANCH
                    if (_622 || _624)
                    {
                        _645 = textureLod(sampler2DArray(xe_texture16_2d_s, xe_sampler16_ppl_a0), _635, _634);
                    }
                    else
                    {
                        _645 = vec4(0.0);
                    }
                    float _671;
                    SPIRV_CROSS_BRANCH
                    switch (_621)
                    {
                        case 1u:
                        {
                            _671 = _645.x;
                            break;
                        }
                        case 2u:
                        {
                            _671 = (_640.x * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _831 = isnan(0.0) ? _640.x : (isnan(_640.x) ? 0.0 : max(_640.x, 0.0));
                            float _654 = isnan(1.0) ? _831 : (isnan(_831) ? 1.0 : min(_831, 1.0));
                            bool _655 = _654 >= 0.752941191196441650390625;
                            bool _658 = _654 >= 0.2509804069995880126953125;
                            bool _661 = _654 >= 0.3764705955982208251953125;
                            float _662 = _661 ? (_655 ? 0.0078125 : 0.00390625) : (_658 ? 0.001953125 : 0.0009765625);
                            float _666 = ((_654 * 261120.0) * _662) + (_661 ? (_655 ? (-1024.0) : (-256.0)) : (_658 ? (-64.0) : 0.0));
                            _671 = (_666 + trunc(_666 * _662)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _671 = _640.x;
                            break;
                        }
                    }
                    float _697;
                    SPIRV_CROSS_BRANCH
                    switch (_623)
                    {
                        case 1u:
                        {
                            _697 = _645.y;
                            break;
                        }
                        case 2u:
                        {
                            _697 = (_640.y * 2.0) + (-1.0);
                            break;
                        }
                        case 3u:
                        {
                            float _842 = isnan(0.0) ? _640.y : (isnan(_640.y) ? 0.0 : max(_640.y, 0.0));
                            float _680 = isnan(1.0) ? _842 : (isnan(_842) ? 1.0 : min(_842, 1.0));
                            bool _681 = _680 >= 0.752941191196441650390625;
                            bool _684 = _680 >= 0.2509804069995880126953125;
                            bool _687 = _680 >= 0.3764705955982208251953125;
                            float _688 = _687 ? (_681 ? 0.0078125 : 0.00390625) : (_684 ? 0.001953125 : 0.0009765625);
                            float _692 = ((_680 * 261120.0) * _688) + (_687 ? (_681 ? (-1024.0) : (-256.0)) : (_684 ? (-64.0) : 0.0));
                            _697 = (_692 + trunc(_692 * _688)) * 0.000977517105638980865478515625;
                            break;
                        }
                        default:
                        {
                            _697 = _640.y;
                            break;
                        }
                    }
                    float _699 = ldexp(1.0, bitfieldExtract(_630, int(13u), int(6u)));
                    vec2 _702 = vec2(_671 * _699, _697 * _699);
                    xe_var_registers[16] = vec4(_702.x, _702.y, vec4(xe_var_registers[16].x, xe_var_registers[16].y, xe_var_registers[16].z, vec2(0.0, 1.0).x).z, vec4(xe_var_registers[16].x, xe_var_registers[16].y, xe_var_registers[16].z, vec2(0.0, 1.0).x).w);
                }
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[4].w + xe_uniform_float_constants.float_constants[4].x;
                vec2 _719 = vec2(equal(xe_uniform_float_constants.float_constants[6].wy, xe_uniform_float_constants.float_constants[2].xy));
                float _723 = xe_var_previous_scalar;
                float _724 = xe_uniform_float_constants.float_constants[1].x + _723;
                xe_var_previous_scalar = _724;
                int _727 = xe_var_loop_address.x + 44;
                xe_var_registers[_727] = vec4(xe_var_registers[_727].x, _719.x, _719.y, xe_var_registers[_727].w);
                int _733 = xe_var_loop_address.x + 44;
                vec4 _735 = xe_var_registers[_733];
                _735.z = _724;
                _735.w = _724;
                xe_var_registers[_733] = _735;
                bool _741 = xe_uniform_float_constants.float_constants[0].y == 0.0;
                xe_var_predicate = _741;
                xe_var_previous_scalar = _741 ? 0.0 : xe_uniform_float_constants.float_constants[0].y;
                break;
            }
        }
        break;
    }
    uint _749 = xe_uniform_system_constants.flags & 1024u;
    bool _750 = _749 != 0u;
    float _751 = 1.0 / gl_Position.w;
    float _752 = _750 ? gl_Position.w : _751;
    uint _755 = xe_uniform_system_constants.flags & 256u;
    bool _756 = _755 != 0u;
    vec2 _757 = gl_Position.xy * _752;
    bvec2 _758 = bvec2(_756);
    vec2 _759 = mix(gl_Position.xy, _757, _758);
    uint _762 = xe_uniform_system_constants.flags & 512u;
    bool _763 = _762 != 0u;
    float _764 = gl_Position.z * _752;
    float _765 = _763 ? _764 : gl_Position.z;
    vec3 _766 = vec3(_759, _765);
    vec3 _770 = _766 * xe_uniform_system_constants.ndc_scale;
    vec3 _773 = xe_uniform_system_constants.ndc_offset * _752;
    vec3 _774 = _770 + _773;
    vec4 _775 = vec4(_774, _752);
    gl_Position = _775;
}

