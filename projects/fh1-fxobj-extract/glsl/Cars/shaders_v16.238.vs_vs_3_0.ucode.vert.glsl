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
                    float _272 = abs(xe_uniform_float_constants.float_constants[0].x);
                    vec4 _278 = xe_var_registers[48];
                    float _282 = (_278.y >= _278.w) ? _278.y : _278.w;
                    xe_var_previous_scalar = _282;
                    int _285 = xe_var_loop_address.x + 33;
                    vec4 _287 = xe_var_registers[_285];
                    _287.x = (_272 < xe_var_registers[47].z) ? _272 : xe_var_registers[47].z;
                    xe_var_registers[_285] = _287;
                    float _489 = isnan(0.0) ? _282 : (isnan(_282) ? 0.0 : max(_282, 0.0));
                    float _290 = isnan(1.0) ? _489 : (isnan(_489) ? 1.0 : min(_489, 1.0));
                    vec4 _291 = xe_var_registers[44];
                    _291.y = _290;
                    _291.z = _290;
                    xe_var_registers[44] = _291;
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].x);
                }
                uint _304 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_304, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_304 == 0u)
                {
                    _230 = 3211;
                    _231 = _230;
                    continue;
                }
                uvec4 _318 = xe_var_loop_count;
                uint _320 = _318.x - 1u;
                ivec4 _321 = xe_var_loop_address;
                if (_320 != 0u)
                {
                    uvec4 _325 = _318;
                    _325.x = _320;
                    xe_var_loop_count = _325;
                    ivec4 _332 = _321;
                    _332.x = _321.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _332;
                    _230 = 7087;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_318.yzw, 0u);
                xe_var_loop_address = ivec4(_321.yzw, 0);
                uvec4 _342 = xe_var_loop_count;
                uint _344 = _342.x - 1u;
                ivec4 _345 = xe_var_loop_address;
                if (_344 != 0u)
                {
                    uvec4 _349 = _342;
                    _349.x = _344;
                    xe_var_loop_count = _349;
                    ivec4 _356 = _345;
                    _356.x = _345.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _356;
                    _230 = 3298;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_342.yzw, 0u);
                xe_var_loop_address = ivec4(_345.yzw, 0);
                uint _369 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_369, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_369 == 0u)
                {
                    _230 = 1163;
                    _231 = _230;
                    continue;
                }
                uvec4 _385 = xe_var_loop_count;
                uint _387 = _385.x - 1u;
                ivec4 _388 = xe_var_loop_address;
                if (_387 != 0u)
                {
                    uvec4 _392 = _385;
                    _392.x = _387;
                    xe_var_loop_count = _392;
                    ivec4 _399 = _388;
                    _399.x = _388.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _399;
                    _230 = 4592;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_385.yzw, 0u);
                xe_var_loop_address = ivec4(_388.yzw, 0);
                uvec4 _409 = xe_var_loop_count;
                uint _411 = _409.x - 1u;
                ivec4 _412 = xe_var_loop_address;
                if (_411 != 0u)
                {
                    uvec4 _416 = _409;
                    _416.x = _411;
                    xe_var_loop_count = _416;
                    ivec4 _423 = _412;
                    _423.x = _412.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _423;
                    _230 = 3247;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_409.yzw, 0u);
                xe_var_loop_address = ivec4(_412.yzw, 0);
                uvec4 _433 = xe_var_loop_count;
                uint _435 = _433.x - 1u;
                ivec4 _436 = xe_var_loop_address;
                if (_435 != 0u)
                {
                    uvec4 _440 = _433;
                    _440.x = _435;
                    xe_var_loop_count = _440;
                    ivec4 _447 = _436;
                    _447.x = _436.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _447;
                    _230 = 3312;
                    _231 = _230;
                    continue;
                }
                xe_var_loop_count = uvec4(_433.yzw, 0u);
                xe_var_loop_address = ivec4(_436.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _462 = xe_uniform_system_constants.flags & 1024u;
    bool _463 = _462 != 0u;
    float _464 = 1.0 / gl_Position.w;
    float _465 = _463 ? gl_Position.w : _464;
    uint _468 = xe_uniform_system_constants.flags & 256u;
    bool _469 = _468 != 0u;
    vec2 _470 = gl_Position.xy * _465;
    bvec2 _471 = bvec2(_469);
    vec2 _472 = mix(gl_Position.xy, _470, _471);
    uint _475 = xe_uniform_system_constants.flags & 512u;
    bool _476 = _475 != 0u;
    float _477 = gl_Position.z * _465;
    float _478 = _476 ? _477 : gl_Position.z;
    vec3 _479 = vec3(_472, _478);
    vec3 _483 = _479 * xe_uniform_system_constants.ndc_scale;
    vec3 _486 = xe_uniform_system_constants.ndc_offset * _465;
    vec3 _487 = _483 + _486;
    vec4 _488 = vec4(_487, _465);
    gl_Position = _488;
}

