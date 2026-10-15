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
precision mediump float;
precision highp int;

layout(binding = 0, std140) uniform XeSystemConstants {
uint flags;
uint vertex_index_load_address;
uint vertex_index_endian;
uint line_loop_closing_index;
int vertex_base_index;
uint vertex_index_reset;
uint compute_memexport_vertex_count;
highp vec4 user_clip_planes[6];
uint vertex_index_min;
uint vertex_index_max;
highp vec3 ndc_scale;
highp float point_vertex_diameter_min;
highp vec3 ndc_offset;
highp float point_vertex_diameter_max;
highp vec2 point_constant_diameter;
highp vec2 point_screen_diameter_to_ndc_radius;
uint textures_resolution_scaled;
uvec4 texture_swizzled_signs[2];
uvec4 texture_swizzles[4];
highp float alpha_test_reference;
uint alpha_to_mask;
uint edram_32bpp_tile_pitch_dwords_scaled;
uint edram_depth_base_dwords_scaled;
highp vec4 color_exp_bias;
highp float edram_poly_offset_front_scale;
highp float edram_poly_offset_back_scale;
highp float edram_poly_offset_front_offset;
highp float edram_poly_offset_back_offset;
uvec2 edram_stencil_front;
uvec2 edram_stencil_back;
uvec4 edram_rt_base_dwords_scaled;
uvec4 edram_rt_format_flags;
uvec4 edram_rt_blend_factors_ops;
uvec4 edram_rt_keep_mask[2];
highp vec4 edram_rt_clamp[4];
highp vec4 edram_blend_constant;
} xe_uniform_system_constants;

layout(binding = 2, std140) uniform XeFloatConstants {
    highp vec4 float_constants[256];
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

layout(binding = 2) uniform highp sampler xe_sampler0_ppp_a0;
layout(binding = 0) uniform samplertexture2DArray xe_texture0_2d_u;
layout(binding = 1) uniform samplertexture2DArray xe_texture0_2d_s;

void main()
{
    bool xe_var_predicate = false;
    uvec4 xe_var_loop_count = uvec4(0u);
    int xe_var_address_register = 0;
    ivec4 xe_var_loop_address = ivec4(0);
    highp float xe_var_previous_scalar = 0.0;
    int xe_var_vfetch_address = 0;
    highp float xe_var_tfetch_lod = 0.0;
    highp vec3 xe_var_tfetch_gradients_h = vec3(0.0);
    highp vec3 xe_var_tfetch_gradients_v = vec3(0.0);
    highp vec4 xe_var_registers[62];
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
    xe_var_registers[58] = vec4(0.0);
    xe_var_registers[59] = vec4(0.0);
    xe_var_registers[60] = vec4(0.0);
    xe_var_registers[61] = vec4(0.0);
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        if (!xe_var_predicate)
        {
            break;
        }
        SPIRV_CROSS_BRANCH
        if (xe_var_predicate)
        {
            uint _247 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
            bool _248 = _247 == 1u;
            int _252 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
            highp float _260 = (float(bitfieldExtract(_252, int(12u), int(10u))) * 0.03125) + 2.9375;
            highp vec3 _261 = vec3(xe_var_registers[1].x + (0.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
            highp vec4 _267;
            SPIRV_CROSS_BRANCH
            if (!_248)
            {
                _267 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _261, _260);
            }
            else
            {
                _267 = vec4(0.0);
            }
            highp vec4 _272;
            SPIRV_CROSS_BRANCH
            if (_248)
            {
                _272 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _261, _260);
            }
            else
            {
                _272 = vec4(0.0);
            }
            highp float _312;
            SPIRV_CROSS_BRANCH
            switch (_247)
            {
                case 1u:
                {
                    _312 = _272.x;
                    break;
                }
                case 2u:
                {
                    _312 = (_267.x * 2.0) + (-1.0);
                    break;
                }
                case 3u:
                {
                    highp float _361 = isnan(0.0) ? _267.x : (isnan(_267.x) ? 0.0 : max(_267.x, 0.0));
                    highp float _283 = isnan(1.0) ? _361 : (isnan(_361) ? 1.0 : min(_361, 1.0));
                    bool _285 = _283 >= 0.752941191196441650390625;
                    bool _293 = _283 >= 0.2509804069995880126953125;
                    bool _300 = _283 >= 0.3764705955982208251953125;
                    highp float _301 = _300 ? (_285 ? 0.0078125 : 0.00390625) : (_293 ? 0.001953125 : 0.0009765625);
                    highp float _306 = ((_283 * 261120.0) * _301) + (_300 ? (_285 ? (-1024.0) : (-256.0)) : (_293 ? (-64.0) : 0.0));
                    _312 = (_306 + trunc(_306 * _301)) * 0.000977517105638980865478515625;
                    break;
                }
                default:
                {
                    _312 = _267.x;
                    break;
                }
            }
            xe_var_registers[0] = vec4(_312 * ldexp(1.0, bitfieldExtract(_252, int(13u), int(6u))));
            highp vec2 _329 = xe_uniform_float_constants.float_constants[xe_var_loop_address.x].wx + xe_uniform_float_constants.float_constants[97].wy;
            xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[154].z) + (-xe_uniform_float_constants.float_constants[154].x);
            xe_var_registers[12] = vec4(xe_var_registers[12].x, _329.x, _329.y, xe_var_registers[12].w);
            xe_var_previous_scalar = xe_uniform_float_constants.float_constants[55].w + xe_uniform_float_constants.float_constants[55].x;
            xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 190);
            xe_var_registers[0] = vec4(0.0);
            xe_var_registers[61] = vec4(vec3(0.0).y, vec3(0.0).z, vec2(0.0, 1.0).x, vec3(0.0).x);
            break;
        }
        break;
    }
}

