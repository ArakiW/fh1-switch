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
    vec4 float_constants[1];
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
    vec4 xe_var_registers[51];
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
    uint _196 = uint(gl_VertexIndex);
    uint _200 = (_196 != xe_uniform_system_constants.line_loop_closing_index) ? _196 : 0u;
    bool _206 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _215;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _206)
    {
        _215 = ((_200 >> 8u) & 16711935u) | ((_200 & 16711935u) << 8u);
    }
    else
    {
        _215 = _200;
    }
    uint _223;
    if (_206 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _223 = bitfieldInsert(_215 >> 16u, _215, 16, 16);
    }
    else
    {
        _223 = _215;
    }
    xe_var_registers[0].x = float(clamp((_223 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _242;
    int _243 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_243)
        {
            case 0:
            {
            }
            case 2:
            {
                uvec4 _247 = xe_var_loop_count;
                uint _249 = _247.x - 1u;
                ivec4 _250 = xe_var_loop_address;
                if (_249 != 0u)
                {
                    uvec4 _254 = _247;
                    _254.x = _249;
                    xe_var_loop_count = _254;
                    ivec4 _261 = _250;
                    _261.x = _250.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].w), 16, 8);
                    xe_var_loop_address = _261;
                    _242 = 2;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_247.yzw, 0u);
                xe_var_loop_address = ivec4(_250.yzw, 0);
                uvec4 _270 = xe_var_loop_count;
                uint _272 = _270.x - 1u;
                ivec4 _273 = xe_var_loop_address;
                if (_272 != 0u)
                {
                    uvec4 _277 = _270;
                    _277.x = _272;
                    xe_var_loop_count = _277;
                    ivec4 _284 = _273;
                    _284.x = _273.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].z), 16, 8);
                    xe_var_loop_address = _284;
                    _242 = 644;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_270.yzw, 0u);
                xe_var_loop_address = ivec4(_273.yzw, 0);
                uvec4 _294 = xe_var_loop_count;
                uint _296 = _294.x - 1u;
                ivec4 _297 = xe_var_loop_address;
                if (_296 != 0u)
                {
                    uvec4 _301 = _294;
                    _301.x = _296;
                    xe_var_loop_count = _301;
                    ivec4 _308 = _297;
                    _308.x = _297.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].w), 16, 8);
                    xe_var_loop_address = _308;
                    _242 = 2056;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_294.yzw, 0u);
                xe_var_loop_address = ivec4(_297.yzw, 0);
                uvec4 _318 = xe_var_loop_count;
                uint _320 = _318.x - 1u;
                ivec4 _321 = xe_var_loop_address;
                if (_320 != 0u)
                {
                    uvec4 _325 = _318;
                    _325.x = _320;
                    xe_var_loop_count = _325;
                    ivec4 _332 = _321;
                    _332.x = _321.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].y), 16, 8);
                    xe_var_loop_address = _332;
                    _242 = 7936;
                    _243 = _242;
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
                    _356.x = _345.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].z), 16, 8);
                    xe_var_loop_address = _356;
                    _242 = 1536;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_342.yzw, 0u);
                xe_var_loop_address = ivec4(_345.yzw, 0);
                uvec4 _366 = xe_var_loop_count;
                uint _368 = _366.x - 1u;
                ivec4 _369 = xe_var_loop_address;
                if (_368 != 0u)
                {
                    uvec4 _373 = _366;
                    _373.x = _368;
                    xe_var_loop_count = _373;
                    ivec4 _380 = _369;
                    _380.x = _369.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[2].x), 16, 8);
                    xe_var_loop_address = _380;
                    _242 = 761;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_366.yzw, 0u);
                xe_var_loop_address = ivec4(_369.yzw, 0);
                uvec4 _390 = xe_var_loop_count;
                uint _392 = _390.x - 1u;
                ivec4 _393 = xe_var_loop_address;
                if (_392 != 0u)
                {
                    uvec4 _397 = _390;
                    _397.x = _392;
                    xe_var_loop_count = _397;
                    ivec4 _404 = _393;
                    _404.x = _393.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].w), 16, 8);
                    xe_var_loop_address = _404;
                    _242 = 779;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_390.yzw, 0u);
                xe_var_loop_address = ivec4(_393.yzw, 0);
                uvec4 _414 = xe_var_loop_count;
                uint _416 = _414.x - 1u;
                ivec4 _417 = xe_var_loop_address;
                if (_416 != 0u)
                {
                    uvec4 _421 = _414;
                    _421.x = _416;
                    xe_var_loop_count = _421;
                    ivec4 _428 = _417;
                    _428.x = _417.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _428;
                    _242 = 768;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_414.yzw, 0u);
                xe_var_loop_address = ivec4(_417.yzw, 0);
                uvec4 _438 = xe_var_loop_count;
                uint _440 = _438.x - 1u;
                ivec4 _441 = xe_var_loop_address;
                if (_440 != 0u)
                {
                    uvec4 _445 = _438;
                    _445.x = _440;
                    xe_var_loop_count = _445;
                    ivec4 _452 = _441;
                    _452.x = _441.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _452;
                    _242 = 7687;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_438.yzw, 0u);
                xe_var_loop_address = ivec4(_441.yzw, 0);
                uvec4 _462 = xe_var_loop_count;
                uint _464 = _462.x - 1u;
                ivec4 _465 = xe_var_loop_address;
                if (_464 != 0u)
                {
                    uvec4 _469 = _462;
                    _469.x = _464;
                    xe_var_loop_count = _469;
                    ivec4 _476 = _465;
                    _476.x = _465.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _476;
                    _242 = 768;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_462.yzw, 0u);
                xe_var_loop_address = ivec4(_465.yzw, 0);
                uvec4 _485 = xe_var_loop_count;
                uint _487 = _485.x - 1u;
                ivec4 _488 = xe_var_loop_address;
                if (_487 != 0u)
                {
                    uvec4 _492 = _485;
                    _492.x = _487;
                    xe_var_loop_count = _492;
                    ivec4 _499 = _488;
                    _499.x = _488.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].x), 16, 8);
                    xe_var_loop_address = _499;
                    _242 = 6912;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_485.yzw, 0u);
                xe_var_loop_address = ivec4(_488.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    vec3 _521 = abs(xe_uniform_float_constants.float_constants[0].xzw) + abs(xe_uniform_float_constants.float_constants[0].yxx);
                    float _525 = abs(xe_uniform_float_constants.float_constants[0].y);
                    bool _526 = _525 == 0.0;
                    xe_var_predicate = _526;
                    float _527 = _526 ? 0.0 : _525;
                    xe_var_previous_scalar = _527;
                    vec3 _595 = mix(mix(max(_521, vec3(0.0)), vec3(0.0), isnan(_521)), _521, isnan(vec3(0.0)));
                    vec3 _529 = mix(mix(min(_595, vec3(1.0)), vec3(1.0), isnan(_595)), _595, isnan(vec3(1.0)));
                    xe_var_registers[4] = vec4(_529.x, xe_var_registers[4].y, _529.y, _529.z);
                    vec4 _533 = xe_var_registers[50];
                    _533.x = _527;
                    _533.y = _527;
                    _533.z = _527;
                    xe_var_registers[50] = _533;
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 154);
                    xe_var_registers[0] = vec4(0.0);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                    xe_var_registers[0] = vec4(0.0);
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                }
                break;
            }
        }
        break;
    }
    uint _568 = xe_uniform_system_constants.flags & 1024u;
    bool _569 = _568 != 0u;
    float _570 = 1.0 / gl_Position.w;
    float _571 = _569 ? gl_Position.w : _570;
    uint _574 = xe_uniform_system_constants.flags & 256u;
    bool _575 = _574 != 0u;
    vec2 _576 = gl_Position.xy * _571;
    bvec2 _577 = bvec2(_575);
    vec2 _578 = mix(gl_Position.xy, _576, _577);
    uint _581 = xe_uniform_system_constants.flags & 512u;
    bool _582 = _581 != 0u;
    float _583 = gl_Position.z * _571;
    float _584 = _582 ? _583 : gl_Position.z;
    vec3 _585 = vec3(_578, _584);
    vec3 _589 = _585 * xe_uniform_system_constants.ndc_scale;
    vec3 _592 = xe_uniform_system_constants.ndc_offset * _571;
    vec3 _593 = _589 + _592;
    vec4 _594 = vec4(_593, _571);
    gl_Position = _594;
}

