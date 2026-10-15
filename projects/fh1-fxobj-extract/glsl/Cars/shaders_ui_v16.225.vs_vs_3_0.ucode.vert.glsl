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
                    xe_var_previous_scalar = xe_var_registers[48].x + xe_var_registers[48].y;
                    int _275 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_275].z)) + (-abs(xe_uniform_float_constants.float_constants[_275].x));
                }
                uint _288 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_288, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_288 == 0u)
                {
                    _231 = 3211;
                    _232 = _231;
                    continue;
                }
                uvec4 _302 = xe_var_loop_count;
                uint _304 = _302.x - 1u;
                ivec4 _305 = xe_var_loop_address;
                if (_304 != 0u)
                {
                    uvec4 _309 = _302;
                    _309.x = _304;
                    xe_var_loop_count = _309;
                    ivec4 _316 = _305;
                    _316.x = _305.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _316;
                    _231 = 7087;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_302.yzw, 0u);
                xe_var_loop_address = ivec4(_305.yzw, 0);
                uvec4 _326 = xe_var_loop_count;
                uint _328 = _326.x - 1u;
                ivec4 _329 = xe_var_loop_address;
                if (_328 != 0u)
                {
                    uvec4 _333 = _326;
                    _333.x = _328;
                    xe_var_loop_count = _333;
                    ivec4 _340 = _329;
                    _340.x = _329.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _340;
                    _231 = 3298;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_326.yzw, 0u);
                xe_var_loop_address = ivec4(_329.yzw, 0);
                uint _353 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_353, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_353 == 0u)
                {
                    _231 = 1163;
                    _232 = _231;
                    continue;
                }
                uvec4 _369 = xe_var_loop_count;
                uint _371 = _369.x - 1u;
                ivec4 _372 = xe_var_loop_address;
                if (_371 != 0u)
                {
                    uvec4 _376 = _369;
                    _376.x = _371;
                    xe_var_loop_count = _376;
                    ivec4 _383 = _372;
                    _383.x = _372.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _383;
                    _231 = 4592;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_369.yzw, 0u);
                xe_var_loop_address = ivec4(_372.yzw, 0);
                uvec4 _393 = xe_var_loop_count;
                uint _395 = _393.x - 1u;
                ivec4 _396 = xe_var_loop_address;
                if (_395 != 0u)
                {
                    uvec4 _400 = _393;
                    _400.x = _395;
                    xe_var_loop_count = _400;
                    ivec4 _407 = _396;
                    _407.x = _396.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _407;
                    _231 = 3247;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_393.yzw, 0u);
                xe_var_loop_address = ivec4(_396.yzw, 0);
                uvec4 _417 = xe_var_loop_count;
                uint _419 = _417.x - 1u;
                ivec4 _420 = xe_var_loop_address;
                if (_419 != 0u)
                {
                    uvec4 _424 = _417;
                    _424.x = _419;
                    xe_var_loop_count = _424;
                    ivec4 _431 = _420;
                    _431.x = _420.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _431;
                    _231 = 3312;
                    _232 = _231;
                    continue;
                }
                xe_var_loop_count = uvec4(_417.yzw, 0u);
                xe_var_loop_address = ivec4(_420.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _446 = xe_uniform_system_constants.flags & 1024u;
    bool _447 = _446 != 0u;
    float _448 = 1.0 / gl_Position.w;
    float _449 = _447 ? gl_Position.w : _448;
    uint _451 = xe_uniform_system_constants.flags & 256u;
    bool _452 = _451 != 0u;
    vec2 _453 = gl_Position.xy * _449;
    bvec2 _454 = bvec2(_452);
    vec2 _455 = mix(gl_Position.xy, _453, _454);
    uint _458 = xe_uniform_system_constants.flags & 512u;
    bool _459 = _458 != 0u;
    float _460 = gl_Position.z * _449;
    float _461 = _459 ? _460 : gl_Position.z;
    vec3 _462 = vec3(_455, _461);
    vec3 _466 = _462 * xe_uniform_system_constants.ndc_scale;
    vec3 _469 = xe_uniform_system_constants.ndc_offset * _449;
    vec3 _470 = _466 + _469;
    vec4 _471 = vec4(_470, _449);
    gl_Position = _471;
}

