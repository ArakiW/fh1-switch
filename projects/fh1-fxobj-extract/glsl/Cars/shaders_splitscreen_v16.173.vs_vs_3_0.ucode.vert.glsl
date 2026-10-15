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

layout(binding = 2) uniform highp sampler xe_sampler0_ppp_a0;
layout(binding = 0) uniform samplertexture2DArray xe_texture0_2d_u;
layout(binding = 1) uniform samplertexture2DArray xe_texture0_2d_s;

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
    vec4 xe_var_registers[3];
    xe_var_registers[0] = vec4(0.0);
    xe_var_registers[1] = vec4(0.0);
    xe_var_registers[2] = vec4(0.0);
    uint _100 = uint(gl_VertexIndex);
    uint _105 = (_100 != xe_uniform_system_constants.line_loop_closing_index) ? _100 : 0u;
    bool _112 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _121;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _112)
    {
        _121 = ((_105 >> 8u) & 16711935u) | ((_105 & 16711935u) << 8u);
    }
    else
    {
        _121 = _105;
    }
    uint _129;
    if (_112 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _129 = bitfieldInsert(_121 >> 16u, _121, 16, 16);
    }
    else
    {
        _129 = _121;
    }
    xe_var_registers[0].x = float(clamp((_129 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _151;
    int _152 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_152)
        {
            case 0:
            {
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[95].x + xe_uniform_float_constants.float_constants[95].y;
                uint _187 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
                bool _188 = _187 == 1u;
                int _192 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
                float _200 = (float(bitfieldExtract(_192, int(12u), int(10u))) * 0.03125) + (-2.0);
                vec3 _201 = vec3(xe_var_registers[2].x + (7.50146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
                vec4 _207;
                SPIRV_CROSS_BRANCH
                if (!_188)
                {
                    _207 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _201, _200);
                }
                else
                {
                    _207 = vec4(0.0);
                }
                vec4 _212;
                SPIRV_CROSS_BRANCH
                if (_188)
                {
                    _212 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _201, _200);
                }
                else
                {
                    _212 = vec4(0.0);
                }
                float _252;
                SPIRV_CROSS_BRANCH
                switch (_187)
                {
                    case 1u:
                    {
                        _252 = _212.x;
                        break;
                    }
                    case 2u:
                    {
                        _252 = (_207.x * 2.0) + (-1.0);
                        break;
                    }
                    case 3u:
                    {
                        float _433 = isnan(0.0) ? _207.x : (isnan(_207.x) ? 0.0 : max(_207.x, 0.0));
                        float _223 = isnan(1.0) ? _433 : (isnan(_433) ? 1.0 : min(_433, 1.0));
                        bool _225 = _223 >= 0.752941191196441650390625;
                        bool _233 = _223 >= 0.2509804069995880126953125;
                        bool _240 = _223 >= 0.3764705955982208251953125;
                        float _241 = _240 ? (_225 ? 0.0078125 : 0.00390625) : (_233 ? 0.001953125 : 0.0009765625);
                        float _246 = ((_223 * 261120.0) * _241) + (_240 ? (_225 ? (-1024.0) : (-256.0)) : (_233 ? (-64.0) : 0.0));
                        _252 = (_246 + trunc(_246 * _241)) * 0.000977517105638980865478515625;
                        break;
                    }
                    default:
                    {
                        _252 = _207.x;
                        break;
                    }
                }
                xe_var_registers[0] = vec4(_252 * ldexp(1.0, bitfieldExtract(_192, int(13u), int(6u))));
                int _261 = xe_var_address_register + 136;
                xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_261].y)) + (-abs(xe_uniform_float_constants.float_constants[_261].x));
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[33].w + xe_uniform_float_constants.float_constants[33].x;
                break;
            }
        }
        break;
    }
    uint _405 = xe_uniform_system_constants.flags & 1024u;
    bool _406 = _405 != 0u;
    float _407 = 1.0 / gl_Position.w;
    float _408 = _406 ? gl_Position.w : _407;
    uint _410 = xe_uniform_system_constants.flags & 256u;
    bool _411 = _410 != 0u;
    vec2 _412 = gl_Position.xy * _408;
    bvec2 _413 = bvec2(_411);
    vec2 _414 = mix(gl_Position.xy, _412, _413);
    uint _417 = xe_uniform_system_constants.flags & 512u;
    bool _418 = _417 != 0u;
    float _419 = gl_Position.z * _408;
    float _420 = _418 ? _419 : gl_Position.z;
    vec3 _421 = vec3(_414, _420);
    vec3 _426 = _421 * xe_uniform_system_constants.ndc_scale;
    vec3 _430 = xe_uniform_system_constants.ndc_offset * _408;
    vec3 _431 = _426 + _430;
    vec4 _432 = vec4(_431, _408);
    gl_Position = _432;
}

