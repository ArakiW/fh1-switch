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
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[136].w) + abs(xe_uniform_float_constants.float_constants[136].x);
                    vec3 _286 = abs(xe_uniform_float_constants.float_constants[0].xyw) + abs(xe_uniform_float_constants.float_constants[0].zyx);
                    float _290 = abs(xe_uniform_float_constants.float_constants[8].y);
                    float _292 = abs(xe_uniform_float_constants.float_constants[8].x);
                    float _293 = floor(_290);
                    float _487 = isnan(-256.0) ? _293 : (isnan(_293) ? (-256.0) : max(_293, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _487 : (isnan(_487) ? 255.0 : min(_487, 255.0)));
                    float _299 = (_290 >= _292) ? _290 : _292;
                    xe_var_previous_scalar = _299;
                    vec3 _498 = mix(mix(max(_286, vec3(0.0)), vec3(0.0), isnan(_286)), _286, isnan(vec3(0.0)));
                    vec3 _303 = mix(mix(min(_498, vec3(1.0)), vec3(1.0), isnan(_498)), _498, isnan(vec3(1.0)));
                    xe_var_registers[xe_var_loop_address.x] = vec4(_303.x, _303.y, xe_var_registers[xe_var_loop_address.x].z, _303.z);
                    int _309 = xe_var_loop_address.x + 54;
                    float _509 = isnan(0.0) ? _299 : (isnan(_299) ? 0.0 : max(_299, 0.0));
                    float _311 = isnan(1.0) ? _509 : (isnan(_509) ? 1.0 : min(_509, 1.0));
                    vec4 _312 = xe_var_registers[_309];
                    _312.x = _311;
                    _312.w = _311;
                    xe_var_registers[_309] = _312;
                    int _316 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_316].z) + (-xe_uniform_float_constants.float_constants[_316].x);
                }
                uint _327 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_327, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_327 == 0u)
                {
                    _239 = 3211;
                    _240 = _239;
                    continue;
                }
                uvec4 _341 = xe_var_loop_count;
                uint _343 = _341.x - 1u;
                ivec4 _344 = xe_var_loop_address;
                if (_343 != 0u)
                {
                    uvec4 _348 = _341;
                    _348.x = _343;
                    xe_var_loop_count = _348;
                    ivec4 _355 = _344;
                    _355.x = _344.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _355;
                    _239 = 7087;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_341.yzw, 0u);
                xe_var_loop_address = ivec4(_344.yzw, 0);
                uint _368 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_368, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_368 == 0u)
                {
                    _239 = 1163;
                    _240 = _239;
                    continue;
                }
                uvec4 _384 = xe_var_loop_count;
                uint _386 = _384.x - 1u;
                ivec4 _387 = xe_var_loop_address;
                if (_386 != 0u)
                {
                    uvec4 _391 = _384;
                    _391.x = _386;
                    xe_var_loop_count = _391;
                    ivec4 _398 = _387;
                    _398.x = _387.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _398;
                    _239 = 4592;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_384.yzw, 0u);
                xe_var_loop_address = ivec4(_387.yzw, 0);
                uvec4 _408 = xe_var_loop_count;
                uint _410 = _408.x - 1u;
                ivec4 _411 = xe_var_loop_address;
                if (_410 != 0u)
                {
                    uvec4 _415 = _408;
                    _415.x = _410;
                    xe_var_loop_count = _415;
                    ivec4 _422 = _411;
                    _422.x = _411.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _422;
                    _239 = 3247;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_408.yzw, 0u);
                xe_var_loop_address = ivec4(_411.yzw, 0);
                uvec4 _432 = xe_var_loop_count;
                uint _434 = _432.x - 1u;
                ivec4 _435 = xe_var_loop_address;
                if (_434 != 0u)
                {
                    uvec4 _439 = _432;
                    _439.x = _434;
                    xe_var_loop_count = _439;
                    ivec4 _446 = _435;
                    _446.x = _435.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _446;
                    _239 = 3312;
                    _240 = _239;
                    continue;
                }
                xe_var_loop_count = uvec4(_432.yzw, 0u);
                xe_var_loop_address = ivec4(_435.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _461 = xe_uniform_system_constants.flags & 1024u;
    bool _462 = _461 != 0u;
    float _463 = 1.0 / gl_Position.w;
    float _464 = _462 ? gl_Position.w : _463;
    uint _466 = xe_uniform_system_constants.flags & 256u;
    bool _467 = _466 != 0u;
    vec2 _468 = gl_Position.xy * _464;
    bvec2 _469 = bvec2(_467);
    vec2 _470 = mix(gl_Position.xy, _468, _469);
    uint _473 = xe_uniform_system_constants.flags & 512u;
    bool _474 = _473 != 0u;
    float _475 = gl_Position.z * _464;
    float _476 = _474 ? _475 : gl_Position.z;
    vec3 _477 = vec3(_470, _476);
    vec3 _481 = _477 * xe_uniform_system_constants.ndc_scale;
    vec3 _484 = xe_uniform_system_constants.ndc_offset * _464;
    vec3 _485 = _481 + _484;
    vec4 _486 = vec4(_485, _464);
    gl_Position = _486;
}

