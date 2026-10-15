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
    highp vec4 float_constants[1];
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
    highp vec4 xe_var_registers[1];
    xe_var_registers[0] = vec4(0.0);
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
            uint _125 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
            bool _126 = _125 == 1u;
            uint _127 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(4u), int(2u));
            bool _128 = _127 == 1u;
            int _135 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
            highp float _141 = float(bitfieldExtract(_135, int(12u), int(10u))) * 0.03125;
            highp vec3 _142 = vec3(xe_var_registers[0].x + (0.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
            highp vec4 _148;
            SPIRV_CROSS_BRANCH
            if (!(_126 && _128))
            {
                _148 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _142, _141);
            }
            else
            {
                _148 = vec4(0.0);
            }
            highp vec4 _153;
            SPIRV_CROSS_BRANCH
            if (_126 || _128)
            {
                _153 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _142, _141);
            }
            else
            {
                _153 = vec4(0.0);
            }
            highp float _193;
            SPIRV_CROSS_BRANCH
            switch (_125)
            {
                case 1u:
                {
                    _193 = _153.x;
                    break;
                }
                case 2u:
                {
                    _193 = (_148.x * 2.0) + (-1.0);
                    break;
                }
                case 3u:
                {
                    highp float _360 = isnan(0.0) ? _148.x : (isnan(_148.x) ? 0.0 : max(_148.x, 0.0));
                    highp float _164 = isnan(1.0) ? _360 : (isnan(_360) ? 1.0 : min(_360, 1.0));
                    bool _166 = _164 >= 0.752941191196441650390625;
                    bool _174 = _164 >= 0.2509804069995880126953125;
                    bool _181 = _164 >= 0.3764705955982208251953125;
                    highp float _182 = _181 ? (_166 ? 0.0078125 : 0.00390625) : (_174 ? 0.001953125 : 0.0009765625);
                    highp float _187 = ((_164 * 261120.0) * _182) + (_181 ? (_166 ? (-1024.0) : (-256.0)) : (_174 ? (-64.0) : 0.0));
                    _193 = (_187 + trunc(_187 * _182)) * 0.000977517105638980865478515625;
                    break;
                }
                default:
                {
                    _193 = _148.x;
                    break;
                }
            }
            highp float _219;
            SPIRV_CROSS_BRANCH
            switch (_127)
            {
                case 1u:
                {
                    _219 = _153.z;
                    break;
                }
                case 2u:
                {
                    _219 = (_148.z * 2.0) + (-1.0);
                    break;
                }
                case 3u:
                {
                    highp float _371 = isnan(0.0) ? _148.z : (isnan(_148.z) ? 0.0 : max(_148.z, 0.0));
                    highp float _202 = isnan(1.0) ? _371 : (isnan(_371) ? 1.0 : min(_371, 1.0));
                    bool _203 = _202 >= 0.752941191196441650390625;
                    bool _206 = _202 >= 0.2509804069995880126953125;
                    bool _209 = _202 >= 0.3764705955982208251953125;
                    highp float _210 = _209 ? (_203 ? 0.0078125 : 0.00390625) : (_206 ? 0.001953125 : 0.0009765625);
                    highp float _214 = ((_202 * 261120.0) * _210) + (_209 ? (_203 ? (-1024.0) : (-256.0)) : (_206 ? (-64.0) : 0.0));
                    _219 = (_214 + trunc(_214 * _210)) * 0.000977517105638980865478515625;
                    break;
                }
                default:
                {
                    _219 = _148.z;
                    break;
                }
            }
            highp float _222 = ldexp(1.0, bitfieldExtract(_135, int(13u), int(6u)));
            xe_var_registers[0] = vec2(_193 * _222, _219 * _222).yxxx;
            xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
            highp vec3 _240 = xe_uniform_float_constants.float_constants[0].xyw + xe_uniform_float_constants.float_constants[0].xyw;
            highp float _244 = sqrt(xe_uniform_float_constants.float_constants[0].w);
            xe_var_previous_scalar = _244;
            xe_var_registers[0] = vec4(_240.x, _240.y, xe_var_registers[0].z, _240.z);
            highp vec4 _249 = xe_var_registers[0];
            _249.x = _244;
            _249.w = _244;
            xe_var_registers[0] = _249;
            uint _267 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
            bool _268 = _267 == 1u;
            uint _269 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(4u), int(2u));
            bool _270 = _269 == 1u;
            int _276 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
            highp float _279 = float(bitfieldExtract(_276, int(12u), int(10u))) * 0.03125;
            highp vec3 _280 = vec3(xe_var_registers[0].x + (0.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
            highp vec4 _285;
            SPIRV_CROSS_BRANCH
            if (!(_268 && _270))
            {
                _285 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _280, _279);
            }
            else
            {
                _285 = vec4(0.0);
            }
            highp vec4 _290;
            SPIRV_CROSS_BRANCH
            if (_268 || _270)
            {
                _290 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _280, _279);
            }
            else
            {
                _290 = vec4(0.0);
            }
            highp float _316;
            SPIRV_CROSS_BRANCH
            switch (_267)
            {
                case 1u:
                {
                    _316 = _290.x;
                    break;
                }
                case 2u:
                {
                    _316 = (_285.x * 2.0) + (-1.0);
                    break;
                }
                case 3u:
                {
                    highp float _382 = isnan(0.0) ? _285.x : (isnan(_285.x) ? 0.0 : max(_285.x, 0.0));
                    highp float _299 = isnan(1.0) ? _382 : (isnan(_382) ? 1.0 : min(_382, 1.0));
                    bool _300 = _299 >= 0.752941191196441650390625;
                    bool _303 = _299 >= 0.2509804069995880126953125;
                    bool _306 = _299 >= 0.3764705955982208251953125;
                    highp float _307 = _306 ? (_300 ? 0.0078125 : 0.00390625) : (_303 ? 0.001953125 : 0.0009765625);
                    highp float _311 = ((_299 * 261120.0) * _307) + (_306 ? (_300 ? (-1024.0) : (-256.0)) : (_303 ? (-64.0) : 0.0));
                    _316 = (_311 + trunc(_311 * _307)) * 0.000977517105638980865478515625;
                    break;
                }
                default:
                {
                    _316 = _285.x;
                    break;
                }
            }
            highp float _342;
            SPIRV_CROSS_BRANCH
            switch (_269)
            {
                case 1u:
                {
                    _342 = _290.z;
                    break;
                }
                case 2u:
                {
                    _342 = (_285.z * 2.0) + (-1.0);
                    break;
                }
                case 3u:
                {
                    highp float _393 = isnan(0.0) ? _285.z : (isnan(_285.z) ? 0.0 : max(_285.z, 0.0));
                    highp float _325 = isnan(1.0) ? _393 : (isnan(_393) ? 1.0 : min(_393, 1.0));
                    bool _326 = _325 >= 0.752941191196441650390625;
                    bool _329 = _325 >= 0.2509804069995880126953125;
                    bool _332 = _325 >= 0.3764705955982208251953125;
                    highp float _333 = _332 ? (_326 ? 0.0078125 : 0.00390625) : (_329 ? 0.001953125 : 0.0009765625);
                    highp float _337 = ((_325 * 261120.0) * _333) + (_332 ? (_326 ? (-1024.0) : (-256.0)) : (_329 ? (-64.0) : 0.0));
                    _342 = (_337 + trunc(_337 * _333)) * 0.000977517105638980865478515625;
                    break;
                }
                default:
                {
                    _342 = _285.z;
                    break;
                }
            }
            highp float _344 = ldexp(1.0, bitfieldExtract(_276, int(13u), int(6u)));
            xe_var_registers[0] = vec2(_316 * _344, _342 * _344).yxxx;
            xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[40].x >> 2u);
            xe_var_registers[xe_var_loop_address.x + 16] = vec4(0.0);
            break;
        }
        break;
    }
}

