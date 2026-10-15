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
                int _237 = xe_var_address_register + 136;
                xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_237].z)) + (-abs(xe_uniform_float_constants.float_constants[_237].x));
                uint _272 = bitfieldExtract(xe_uniform_system_constants.texture_swizzled_signs[0].x, int(0u), int(2u));
                bool _273 = _272 == 1u;
                int _277 = int(xe_uniform_fetch_constants.fetch_constants[1].x);
                float _285 = (float(bitfieldExtract(_277, int(12u), int(10u))) * 0.03125) + 0.5;
                vec3 _286 = vec3(xe_var_registers[1].x + (0.00146484375 / float(bitfieldExtract(xe_uniform_fetch_constants.fetch_constants[0].z, int(0u), int(24u)) + 1u)), 0.0, 0.0);
                vec4 _292;
                SPIRV_CROSS_BRANCH
                if (!_273)
                {
                    _292 = textureLod(sampler2DArray(xe_texture0_2d_u, xe_sampler0_ppp_a0), _286, _285);
                }
                else
                {
                    _292 = vec4(0.0);
                }
                vec4 _297;
                SPIRV_CROSS_BRANCH
                if (_273)
                {
                    _297 = textureLod(sampler2DArray(xe_texture0_2d_s, xe_sampler0_ppp_a0), _286, _285);
                }
                else
                {
                    _297 = vec4(0.0);
                }
                float _337;
                SPIRV_CROSS_BRANCH
                switch (_272)
                {
                    case 1u:
                    {
                        _337 = _297.x;
                        break;
                    }
                    case 2u:
                    {
                        _337 = (_292.x * 2.0) + (-1.0);
                        break;
                    }
                    case 3u:
                    {
                        float _577 = isnan(0.0) ? _292.x : (isnan(_292.x) ? 0.0 : max(_292.x, 0.0));
                        float _308 = isnan(1.0) ? _577 : (isnan(_577) ? 1.0 : min(_577, 1.0));
                        bool _310 = _308 >= 0.752941191196441650390625;
                        bool _318 = _308 >= 0.2509804069995880126953125;
                        bool _325 = _308 >= 0.3764705955982208251953125;
                        float _326 = _325 ? (_310 ? 0.0078125 : 0.00390625) : (_318 ? 0.001953125 : 0.0009765625);
                        float _331 = ((_308 * 261120.0) * _326) + (_325 ? (_310 ? (-1024.0) : (-256.0)) : (_318 ? (-64.0) : 0.0));
                        _337 = (_331 + trunc(_331 * _326)) * 0.000977517105638980865478515625;
                        break;
                    }
                    default:
                    {
                        _337 = _292.x;
                        break;
                    }
                }
                xe_var_registers[0] = vec4(_337 * ldexp(1.0, bitfieldExtract(_277, int(13u), int(6u))));
                if (!xe_var_predicate)
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[187].z + xe_uniform_float_constants.float_constants[187].x;
                }
                vec2 _359 = xe_uniform_float_constants.float_constants[0].yw + xe_uniform_float_constants.float_constants[0].yx;
                float _365 = floor(xe_uniform_float_constants.float_constants[50].y);
                float _588 = isnan(-256.0) ? _365 : (isnan(_365) ? (-256.0) : max(_365, -256.0));
                xe_var_address_register = int(isnan(255.0) ? _588 : (isnan(_588) ? 255.0 : min(_588, 255.0)));
                float _370 = (xe_uniform_float_constants.float_constants[50].y >= xe_uniform_float_constants.float_constants[50].x) ? xe_uniform_float_constants.float_constants[50].y : xe_uniform_float_constants.float_constants[50].x;
                xe_var_previous_scalar = _370;
                int _373 = xe_var_loop_address.x + 16;
                vec2 _599 = mix(mix(max(_359, vec2(0.0)), vec2(0.0), isnan(_359)), _359, isnan(vec2(0.0)));
                vec2 _375 = mix(mix(min(_599, vec2(1.0)), vec2(1.0), isnan(_599)), _599, isnan(vec2(1.0)));
                xe_var_registers[_373] = vec4(xe_var_registers[_373].x, _375.x, xe_var_registers[_373].z, _375.y);
                int _380 = xe_var_loop_address.x + 26;
                float _610 = isnan(0.0) ? _370 : (isnan(_370) ? 0.0 : max(_370, 0.0));
                float _382 = isnan(1.0) ? _610 : (isnan(_610) ? 1.0 : min(_610, 1.0));
                vec4 _383 = xe_var_registers[_380];
                _383.x = _382;
                _383.y = _382;
                _383.w = _382;
                xe_var_registers[_380] = _383;
                break;
            }
        }
        break;
    }
    uint _551 = xe_uniform_system_constants.flags & 1024u;
    bool _552 = _551 != 0u;
    float _553 = 1.0 / gl_Position.w;
    float _554 = _552 ? gl_Position.w : _553;
    uint _556 = xe_uniform_system_constants.flags & 256u;
    bool _557 = _556 != 0u;
    vec2 _558 = gl_Position.xy * _554;
    bvec2 _559 = bvec2(_557);
    vec2 _560 = mix(gl_Position.xy, _558, _559);
    uint _563 = xe_uniform_system_constants.flags & 512u;
    bool _564 = _563 != 0u;
    float _565 = gl_Position.z * _554;
    float _566 = _564 ? _565 : gl_Position.z;
    vec3 _567 = vec3(_560, _566);
    vec3 _571 = _567 * xe_uniform_system_constants.ndc_scale;
    vec3 _574 = xe_uniform_system_constants.ndc_offset * _554;
    vec3 _575 = _571 + _574;
    vec4 _576 = vec4(_575, _554);
    gl_Position = _576;
}

