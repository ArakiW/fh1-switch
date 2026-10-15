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
    vec4 float_constants[2];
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
    uint _183 = uint(gl_VertexIndex);
    uint _187 = (_183 != xe_uniform_system_constants.line_loop_closing_index) ? _183 : 0u;
    bool _194 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _203;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _194)
    {
        _203 = ((_187 >> 8u) & 16711935u) | ((_187 & 16711935u) << 8u);
    }
    else
    {
        _203 = _187;
    }
    uint _211;
    if (_194 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _211 = bitfieldInsert(_203 >> 16u, _203, 16, 16);
    }
    else
    {
        _211 = _203;
    }
    xe_var_registers[0].x = float(clamp((_211 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _230;
    int _231 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_231)
        {
            case 0:
            {
                uint _237 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_237, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_237 == 0u)
                {
                    _230 = 203;
                    _231 = _230;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].y;
                    xe_var_predicate = (xe_uniform_float_constants.float_constants[0].w == 0.0) && (xe_uniform_float_constants.float_constants[0].w > 0.0);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].x + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].x);
                }
                uint _289 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_289, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_289 == 0u)
                {
                    _230 = 3211;
                    _231 = _230;
                    continue;
                }
                uvec4 _303 = xe_var_loop_count;
                uint _305 = _303.x - 1u;
                ivec4 _306 = xe_var_loop_address;
                if (_305 != 0u)
                {
                    uvec4 _310 = _303;
                    _310.x = _305;
                    xe_var_loop_count = _310;
                    ivec4 _317 = _306;
                    _317.x = _306.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _317;
                    _230 = 7087;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_303.yzw, 0u);
                xe_var_loop_address = ivec4(_306.yzw, 0);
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
                    _230 = 3298;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_327.yzw, 0u);
                xe_var_loop_address = ivec4(_330.yzw, 0);
                uint _354 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_354, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_354 == 0u)
                {
                    _230 = 1163;
                    _231 = _230;
                    continue;
                }
                uvec4 _370 = xe_var_loop_count;
                uint _372 = _370.x - 1u;
                ivec4 _373 = xe_var_loop_address;
                if (_372 != 0u)
                {
                    uvec4 _377 = _370;
                    _377.x = _372;
                    xe_var_loop_count = _377;
                    ivec4 _384 = _373;
                    _384.x = _373.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _384;
                    _230 = 4592;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_370.yzw, 0u);
                xe_var_loop_address = ivec4(_373.yzw, 0);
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
                    _230 = 3247;
                    _231 = _230;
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
                    _230 = 3312;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_418.yzw, 0u);
                xe_var_loop_address = ivec4(_421.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _447 = xe_uniform_system_constants.flags & 1024u;
    bool _448 = _447 != 0u;
    float _449 = 1.0 / gl_Position.w;
    float _450 = _448 ? gl_Position.w : _449;
    uint _453 = xe_uniform_system_constants.flags & 256u;
    bool _454 = _453 != 0u;
    vec2 _455 = gl_Position.xy * _450;
    bvec2 _456 = bvec2(_454);
    vec2 _457 = mix(gl_Position.xy, _455, _456);
    uint _460 = xe_uniform_system_constants.flags & 512u;
    bool _461 = _460 != 0u;
    float _462 = gl_Position.z * _450;
    float _463 = _461 ? _462 : gl_Position.z;
    vec3 _464 = vec3(_457, _463);
    vec3 _468 = _464 * xe_uniform_system_constants.ndc_scale;
    vec3 _471 = xe_uniform_system_constants.ndc_offset * _450;
    vec3 _472 = _468 + _471;
    vec4 _473 = vec4(_472, _450);
    gl_Position = _473;
}

