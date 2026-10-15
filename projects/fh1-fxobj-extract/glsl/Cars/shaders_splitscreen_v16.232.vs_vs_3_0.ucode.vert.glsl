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
    vec4 xe_var_registers[49];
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
    uint _192 = uint(gl_VertexIndex);
    uint _196 = (_192 != xe_uniform_system_constants.line_loop_closing_index) ? _192 : 0u;
    bool _203 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _212;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _203)
    {
        _212 = ((_196 >> 8u) & 16711935u) | ((_196 & 16711935u) << 8u);
    }
    else
    {
        _212 = _196;
    }
    uint _220;
    if (_203 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _220 = bitfieldInsert(_212 >> 16u, _212, 16, 16);
    }
    else
    {
        _220 = _212;
    }
    xe_var_registers[0].x = float(clamp((_220 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _239;
    int _240 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_240)
        {
            case 0:
            {
                uint _246 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_246, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_246 == 0u)
                {
                    _239 = 203;
                    _240 = _239;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    if (xe_var_predicate)
                    {
                        xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[89].z) + (-xe_uniform_float_constants.float_constants[89].x);
                    }
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[33].w + xe_uniform_float_constants.float_constants[33].x;
                    if (xe_var_predicate)
                    {
                        xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[89].z) + (-xe_uniform_float_constants.float_constants[89].y);
                    }
                }
                uint _299 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_299, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_299 == 0u)
                {
                    _239 = 3211;
                    _240 = _239;
                    continue;
                }
                uvec4 _313 = xe_var_loop_count;
                uint _315 = _313.x - 1u;
                ivec4 _316 = xe_var_loop_address;
                if (_315 != 0u)
                {
                    uvec4 _320 = _313;
                    _320.x = _315;
                    xe_var_loop_count = _320;
                    ivec4 _327 = _316;
                    _327.x = _316.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _327;
                    _239 = 7087;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_313.yzw, 0u);
                xe_var_loop_address = ivec4(_316.yzw, 0);
                uvec4 _337 = xe_var_loop_count;
                uint _339 = _337.x - 1u;
                ivec4 _340 = xe_var_loop_address;
                if (_339 != 0u)
                {
                    uvec4 _344 = _337;
                    _344.x = _339;
                    xe_var_loop_count = _344;
                    ivec4 _351 = _340;
                    _351.x = _340.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _351;
                    _239 = 3298;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_337.yzw, 0u);
                xe_var_loop_address = ivec4(_340.yzw, 0);
                uint _364 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_364, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_364 == 0u)
                {
                    _239 = 1163;
                    _240 = _239;
                    continue;
                }
                uvec4 _380 = xe_var_loop_count;
                uint _382 = _380.x - 1u;
                ivec4 _383 = xe_var_loop_address;
                if (_382 != 0u)
                {
                    uvec4 _387 = _380;
                    _387.x = _382;
                    xe_var_loop_count = _387;
                    ivec4 _394 = _383;
                    _394.x = _383.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _394;
                    _239 = 4592;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_380.yzw, 0u);
                xe_var_loop_address = ivec4(_383.yzw, 0);
                uvec4 _404 = xe_var_loop_count;
                uint _406 = _404.x - 1u;
                ivec4 _407 = xe_var_loop_address;
                if (_406 != 0u)
                {
                    uvec4 _411 = _404;
                    _411.x = _406;
                    xe_var_loop_count = _411;
                    ivec4 _418 = _407;
                    _418.x = _407.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _418;
                    _239 = 3247;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_404.yzw, 0u);
                xe_var_loop_address = ivec4(_407.yzw, 0);
                uvec4 _428 = xe_var_loop_count;
                uint _430 = _428.x - 1u;
                ivec4 _431 = xe_var_loop_address;
                if (_430 != 0u)
                {
                    uvec4 _435 = _428;
                    _435.x = _430;
                    xe_var_loop_count = _435;
                    ivec4 _442 = _431;
                    _442.x = _431.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _442;
                    _239 = 3312;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_428.yzw, 0u);
                xe_var_loop_address = ivec4(_431.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _457 = xe_uniform_system_constants.flags & 1024u;
    bool _458 = _457 != 0u;
    float _459 = 1.0 / gl_Position.w;
    float _460 = _458 ? gl_Position.w : _459;
    uint _462 = xe_uniform_system_constants.flags & 256u;
    bool _463 = _462 != 0u;
    vec2 _464 = gl_Position.xy * _460;
    bvec2 _465 = bvec2(_463);
    vec2 _466 = mix(gl_Position.xy, _464, _465);
    uint _469 = xe_uniform_system_constants.flags & 512u;
    bool _470 = _469 != 0u;
    float _471 = gl_Position.z * _460;
    float _472 = _470 ? _471 : gl_Position.z;
    vec3 _473 = vec3(_466, _472);
    vec3 _477 = _473 * xe_uniform_system_constants.ndc_scale;
    vec3 _480 = xe_uniform_system_constants.ndc_offset * _460;
    vec3 _481 = _477 + _480;
    vec4 _482 = vec4(_481, _460);
    gl_Position = _482;
}

