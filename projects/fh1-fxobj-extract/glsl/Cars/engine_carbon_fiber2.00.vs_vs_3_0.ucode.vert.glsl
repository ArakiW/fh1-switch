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
    vec4 xe_var_registers[55];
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
    uint _204 = uint(gl_VertexIndex);
    uint _208 = (_204 != xe_uniform_system_constants.line_loop_closing_index) ? _204 : 0u;
    bool _215 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _224;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _215)
    {
        _224 = ((_208 >> 8u) & 16711935u) | ((_208 & 16711935u) << 8u);
    }
    else
    {
        _224 = _208;
    }
    uint _232;
    if (_215 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _232 = bitfieldInsert(_224 >> 16u, _224, 16, 16);
    }
    else
    {
        _232 = _224;
    }
    xe_var_registers[0].x = float(clamp((_232 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _251;
    int _252 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_252)
        {
            case 0:
            {
                float _260 = floor(xe_uniform_float_constants.float_constants[0].y);
                float _482 = isnan(-256.0) ? _260 : (isnan(_260) ? (-256.0) : max(_260, -256.0));
                xe_var_address_register = int(isnan(255.0) ? _482 : (isnan(_482) ? 255.0 : min(_482, 255.0)));
                xe_var_previous_scalar = (xe_uniform_float_constants.float_constants[0].y >= xe_uniform_float_constants.float_constants[0].x) ? xe_uniform_float_constants.float_constants[0].y : xe_uniform_float_constants.float_constants[0].x;
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 136);
                xe_var_registers[0] = vec4(0.0, 0.0, 1.0, 0.0);
                uint _305 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
                bool _306 = _305 == 1u;
                int _310 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
                float _318 = (float(bitfieldExtract(_310, int(12u), int(10u))) * 0.03125) + 3.0;
                vec3 _319 = vec3(xe_var_registers[1].x + (3.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
                vec4 _325;
                SPIRV_CROSS_BRANCH
                if (!_306)
                {
                    _325 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _319, _318);
                }
                else
                {
                    _325 = vec4(0.0);
                }
                vec4 _330;
                SPIRV_CROSS_BRANCH
                if (_306)
                {
                    _330 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _319, _318);
                }
                else
                {
                    _330 = vec4(0.0);
                }
                float _369;
                SPIRV_CROSS_BRANCH
                switch (_305)
                {
                    case 1u:
                    {
                        _369 = _330.x;
                        break;
                    }
                    case 2u:
                    {
                        _369 = (_325.x * 2.0) + (-1.0);
                        break;
                    }
                    case 3u:
                    {
                        float _493 = isnan(0.0) ? _325.x : (isnan(_325.x) ? 0.0 : max(_325.x, 0.0));
                        float _341 = isnan(1.0) ? _493 : (isnan(_493) ? 1.0 : min(_493, 1.0));
                        bool _343 = _341 >= 0.752941191196441650390625;
                        bool _350 = _341 >= 0.2509804069995880126953125;
                        bool _357 = _341 >= 0.3764705955982208251953125;
                        float _358 = _357 ? (_343 ? 0.0078125 : 0.00390625) : (_350 ? 0.001953125 : 0.0009765625);
                        float _363 = ((_341 * 261120.0) * _358) + (_357 ? (_343 ? (-1024.0) : (-256.0)) : (_350 ? (-64.0) : 0.0));
                        _369 = (_363 + trunc(_363 * _358)) * 0.000977517105638980865478515625;
                        break;
                    }
                    default:
                    {
                        _369 = _325.x;
                        break;
                    }
                }
                xe_var_registers[0] = vec4(_369 * ldexp(1.0, bitfieldExtract(_310, int(13u), int(6u))));
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[49].w + xe_uniform_float_constants.float_constants[49].x;
                int _389 = xe_var_loop_address.x + 82;
                xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_389].x) + (-xe_uniform_float_constants.float_constants[_389].w);
                break;
            }
        }
        break;
    }
    uint _456 = xe_uniform_system_constants.flags & 1024u;
    bool _457 = _456 != 0u;
    float _458 = 1.0 / gl_Position.w;
    float _459 = _457 ? gl_Position.w : _458;
    uint _461 = xe_uniform_system_constants.flags & 256u;
    bool _462 = _461 != 0u;
    vec2 _463 = gl_Position.xy * _459;
    bvec2 _464 = bvec2(_462);
    vec2 _465 = mix(gl_Position.xy, _463, _464);
    uint _468 = xe_uniform_system_constants.flags & 512u;
    bool _469 = _468 != 0u;
    float _470 = gl_Position.z * _459;
    float _471 = _469 ? _470 : gl_Position.z;
    vec3 _472 = vec3(_465, _471);
    vec3 _476 = _472 * xe_uniform_system_constants.ndc_scale;
    vec3 _479 = xe_uniform_system_constants.ndc_offset * _459;
    vec3 _480 = _476 + _479;
    vec4 _481 = vec4(_480, _459);
    gl_Position = _481;
}

