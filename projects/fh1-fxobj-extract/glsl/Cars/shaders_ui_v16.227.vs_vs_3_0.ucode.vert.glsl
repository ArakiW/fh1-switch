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
                    vec2 _273 = abs(xe_uniform_float_constants.float_constants[97].xw);
                    vec2 _276 = abs(xe_uniform_float_constants.float_constants[44].zx);
                    xe_var_predicate = (_273.y == 0.0) && (_276.y > 0.0);
                    float _281 = _273.x;
                    float _293 = abs(xe_uniform_float_constants.float_constants[224].y);
                    float _295 = abs(xe_uniform_float_constants.float_constants[224].w);
                    float _297 = (_293 >= _295) ? _293 : _295;
                    xe_var_previous_scalar = _297;
                    int _300 = xe_var_loop_address.x + 32;
                    vec4 _302 = xe_var_registers[_300];
                    _302.x = (((_281 == 0.0) && (_276.x > 0.0)) ? (-1.0) : _281) + 1.0;
                    xe_var_registers[_300] = _302;
                    float _508 = isnan(0.0) ? _297 : (isnan(_297) ? 0.0 : max(_297, 0.0));
                    float _305 = isnan(1.0) ? _508 : (isnan(_508) ? 1.0 : min(_508, 1.0));
                    vec4 _306 = xe_var_registers[44];
                    _306.y = _305;
                    _306.z = _305;
                    xe_var_registers[44] = _306;
                    int _311 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_311].z)) + (-abs(xe_uniform_float_constants.float_constants[_311].x));
                }
                uint _324 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_324, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_324 == 0u)
                {
                    _231 = 3211;
                    _232 = _231;
                    continue;
                }
                uvec4 _338 = xe_var_loop_count;
                uint _340 = _338.x - 1u;
                ivec4 _341 = xe_var_loop_address;
                if (_340 != 0u)
                {
                    uvec4 _345 = _338;
                    _345.x = _340;
                    xe_var_loop_count = _345;
                    ivec4 _352 = _341;
                    _352.x = _341.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _352;
                    _231 = 7087;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_338.yzw, 0u);
                xe_var_loop_address = ivec4(_341.yzw, 0);
                uvec4 _362 = xe_var_loop_count;
                uint _364 = _362.x - 1u;
                ivec4 _365 = xe_var_loop_address;
                if (_364 != 0u)
                {
                    uvec4 _369 = _362;
                    _369.x = _364;
                    xe_var_loop_count = _369;
                    ivec4 _376 = _365;
                    _376.x = _365.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _376;
                    _231 = 3298;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_362.yzw, 0u);
                xe_var_loop_address = ivec4(_365.yzw, 0);
                uint _389 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_389, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_389 == 0u)
                {
                    _231 = 1163;
                    _232 = _231;
                    continue;
                }
                uvec4 _405 = xe_var_loop_count;
                uint _407 = _405.x - 1u;
                ivec4 _408 = xe_var_loop_address;
                if (_407 != 0u)
                {
                    uvec4 _412 = _405;
                    _412.x = _407;
                    xe_var_loop_count = _412;
                    ivec4 _419 = _408;
                    _419.x = _408.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _419;
                    _231 = 4592;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_405.yzw, 0u);
                xe_var_loop_address = ivec4(_408.yzw, 0);
                uvec4 _429 = xe_var_loop_count;
                uint _431 = _429.x - 1u;
                ivec4 _432 = xe_var_loop_address;
                if (_431 != 0u)
                {
                    uvec4 _436 = _429;
                    _436.x = _431;
                    xe_var_loop_count = _436;
                    ivec4 _443 = _432;
                    _443.x = _432.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _443;
                    _231 = 3247;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_429.yzw, 0u);
                xe_var_loop_address = ivec4(_432.yzw, 0);
                uvec4 _453 = xe_var_loop_count;
                uint _455 = _453.x - 1u;
                ivec4 _456 = xe_var_loop_address;
                if (_455 != 0u)
                {
                    uvec4 _460 = _453;
                    _460.x = _455;
                    xe_var_loop_count = _460;
                    ivec4 _467 = _456;
                    _467.x = _456.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _467;
                    _231 = 3312;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_453.yzw, 0u);
                xe_var_loop_address = ivec4(_456.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _482 = xe_uniform_system_constants.flags & 1024u;
    bool _483 = _482 != 0u;
    float _484 = 1.0 / gl_Position.w;
    float _485 = _483 ? gl_Position.w : _484;
    uint _487 = xe_uniform_system_constants.flags & 256u;
    bool _488 = _487 != 0u;
    vec2 _489 = gl_Position.xy * _485;
    bvec2 _490 = bvec2(_488);
    vec2 _491 = mix(gl_Position.xy, _489, _490);
    uint _494 = xe_uniform_system_constants.flags & 512u;
    bool _495 = _494 != 0u;
    float _496 = gl_Position.z * _485;
    float _497 = _495 ? _496 : gl_Position.z;
    vec3 _498 = vec3(_491, _497);
    vec3 _502 = _498 * xe_uniform_system_constants.ndc_scale;
    vec3 _505 = xe_uniform_system_constants.ndc_offset * _485;
    vec3 _506 = _502 + _505;
    vec4 _507 = vec4(_506, _485);
    gl_Position = _507;
}

