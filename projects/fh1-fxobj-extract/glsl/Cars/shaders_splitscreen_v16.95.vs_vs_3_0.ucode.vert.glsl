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
            case 7:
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
                    _261.x = _250.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].z), 16, 8);
                    xe_var_loop_address = _261;
                    _242 = 0;
                    _243 = _242;
                    continue;
                }
                xe_var_loop_count = uvec4(_247.yzw, 0u);
                xe_var_loop_address = ivec4(_250.yzw, 0);
                uvec4 _271 = xe_var_loop_count;
                uint _273 = _271.x - 1u;
                ivec4 _274 = xe_var_loop_address;
                bool _275 = _273 != 0u;
                if (_275)
                {
                    uvec4 _278 = _271;
                    _278.x = _273;
                    xe_var_loop_count = _278;
                    int _282 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _283 = bitfieldExtract(_282, 16, 8);
                    int _284 = _274.x + _283;
                    ivec4 _285 = _274;
                    _285.x = _284;
                    xe_var_loop_address = _285;
                    _242 = 1160;
                    _243 = _242;
                    continue;
                }
                uvec4 _290 = uvec4(_271.yzw, 0u);
                xe_var_loop_count = _290;
                ivec4 _294 = ivec4(_274.yzw, 0);
                xe_var_loop_address = _294;
                uvec4 _295 = xe_var_loop_count;
                uint _297 = _295.x - 1u;
                ivec4 _298 = xe_var_loop_address;
                bool _299 = _297 != 0u;
                if (_299)
                {
                    uvec4 _302 = _295;
                    _302.x = _297;
                    xe_var_loop_count = _302;
                    int _306 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _307 = bitfieldExtract(_306, 16, 8);
                    int _308 = _298.x + _307;
                    ivec4 _309 = _298;
                    _309.x = _308;
                    xe_var_loop_address = _309;
                    _242 = 7;
                    _243 = _242;
                    continue;
                }
                uvec4 _313 = uvec4(_295.yzw, 0u);
                xe_var_loop_count = _313;
                ivec4 _317 = ivec4(_298.yzw, 0);
                xe_var_loop_address = _317;
                uvec4 _318 = xe_var_loop_count;
                uint _320 = _318.x - 1u;
                ivec4 _321 = xe_var_loop_address;
                bool _322 = _320 != 0u;
                if (_322)
                {
                    uvec4 _325 = _318;
                    _325.x = _320;
                    xe_var_loop_count = _325;
                    int _329 = int(xe_uniform_bool_loop_constants.loop_constants[2].w);
                    int _330 = bitfieldExtract(_329, 16, 8);
                    int _331 = _321.x + _330;
                    ivec4 _332 = _321;
                    _332.x = _331;
                    xe_var_loop_address = _332;
                    _242 = 7424;
                    _243 = _242;
                    continue;
                }
                uvec4 _337 = uvec4(_318.yzw, 0u);
                xe_var_loop_count = _337;
                ivec4 _341 = ivec4(_321.yzw, 0);
                xe_var_loop_address = _341;
                uvec4 _342 = xe_var_loop_count;
                uint _344 = _342.x - 1u;
                ivec4 _345 = xe_var_loop_address;
                bool _346 = _344 != 0u;
                if (_346)
                {
                    uvec4 _349 = _342;
                    _349.x = _344;
                    xe_var_loop_count = _349;
                    int _353 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _354 = bitfieldExtract(_353, 16, 8);
                    int _355 = _345.x + _354;
                    ivec4 _356 = _345;
                    _356.x = _355;
                    xe_var_loop_address = _356;
                    _242 = 252;
                    _243 = _242;
                    continue;
                }
                uvec4 _361 = uvec4(_342.yzw, 0u);
                xe_var_loop_count = _361;
                ivec4 _365 = ivec4(_345.yzw, 0);
                xe_var_loop_address = _365;
                uvec4 _366 = xe_var_loop_count;
                uint _368 = _366.x - 1u;
                ivec4 _369 = xe_var_loop_address;
                bool _370 = _368 != 0u;
                if (_370)
                {
                    uvec4 _373 = _366;
                    _373.x = _368;
                    xe_var_loop_count = _373;
                    int _377 = int(xe_uniform_bool_loop_constants.loop_constants[1].x);
                    int _378 = bitfieldExtract(_377, 16, 8);
                    int _379 = _369.x + _378;
                    ivec4 _380 = _369;
                    _380.x = _379;
                    xe_var_loop_address = _380;
                    _242 = 7936;
                    _243 = _242;
                    continue;
                }
                uvec4 _385 = uvec4(_366.yzw, 0u);
                xe_var_loop_count = _385;
                ivec4 _389 = ivec4(_369.yzw, 0);
                xe_var_loop_address = _389;
                uvec4 _390 = xe_var_loop_count;
                uint _392 = _390.x - 1u;
                ivec4 _393 = xe_var_loop_address;
                bool _394 = _392 != 0u;
                if (_394)
                {
                    uvec4 _397 = _390;
                    _397.x = _392;
                    xe_var_loop_count = _397;
                    int _401 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _402 = bitfieldExtract(_401, 16, 8);
                    int _403 = _393.x + _402;
                    ivec4 _404 = _393;
                    _404.x = _403;
                    xe_var_loop_address = _404;
                    _242 = 11;
                    _243 = _242;
                    continue;
                }
                uvec4 _408 = uvec4(_390.yzw, 0u);
                xe_var_loop_count = _408;
                ivec4 _412 = ivec4(_393.yzw, 0);
                xe_var_loop_address = _412;
                uvec4 _413 = xe_var_loop_count;
                uint _415 = _413.x - 1u;
                ivec4 _416 = xe_var_loop_address;
                bool _417 = _415 != 0u;
                if (_417)
                {
                    uvec4 _420 = _413;
                    _420.x = _415;
                    xe_var_loop_count = _420;
                    int _424 = int(xe_uniform_bool_loop_constants.loop_constants[1].y);
                    int _425 = bitfieldExtract(_424, 16, 8);
                    int _426 = _416.x + _425;
                    ivec4 _427 = _416;
                    _427.x = _426;
                    xe_var_loop_address = _427;
                    _242 = 1291;
                    _243 = _242;
                    continue;
                }
                uvec4 _432 = uvec4(_413.yzw, 0u);
                xe_var_loop_count = _432;
                ivec4 _436 = ivec4(_416.yzw, 0);
                xe_var_loop_address = _436;
                uvec4 _437 = xe_var_loop_count;
                uint _439 = _437.x - 1u;
                ivec4 _440 = xe_var_loop_address;
                bool _441 = _439 != 0u;
                if (_441)
                {
                    uvec4 _444 = _437;
                    _444.x = _439;
                    xe_var_loop_count = _444;
                    int _448 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _449 = bitfieldExtract(_448, 16, 8);
                    int _450 = _440.x + _449;
                    ivec4 _451 = _440;
                    _451.x = _450;
                    xe_var_loop_address = _451;
                    _242 = 2307;
                    _243 = _242;
                    continue;
                }
                uvec4 _456 = uvec4(_437.yzw, 0u);
                xe_var_loop_count = _456;
                ivec4 _460 = ivec4(_440.yzw, 0);
                xe_var_loop_address = _460;
                uvec4 _461 = xe_var_loop_count;
                uint _463 = _461.x - 1u;
                ivec4 _464 = xe_var_loop_address;
                bool _465 = _463 != 0u;
                if (_465)
                {
                    uvec4 _468 = _461;
                    _468.x = _463;
                    xe_var_loop_count = _468;
                    int _472 = int(xe_uniform_bool_loop_constants.loop_constants[1].z);
                    int _473 = bitfieldExtract(_472, 16, 8);
                    int _474 = _464.x + _473;
                    ivec4 _475 = _464;
                    _475.x = _474;
                    xe_var_loop_address = _475;
                    _242 = 2049;
                    _243 = _242;
                    continue;
                }
                uvec4 _480 = uvec4(_461.yzw, 0u);
                xe_var_loop_count = _480;
                ivec4 _484 = ivec4(_464.yzw, 0);
                xe_var_loop_address = _484;
                uvec4 _485 = xe_var_loop_count;
                uint _487 = _485.x - 1u;
                ivec4 _488 = xe_var_loop_address;
                bool _489 = _487 != 0u;
                if (_489)
                {
                    uvec4 _492 = _485;
                    _492.x = _487;
                    xe_var_loop_count = _492;
                    int _496 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _497 = bitfieldExtract(_496, 16, 8);
                    int _498 = _488.x + _497;
                    ivec4 _499 = _488;
                    _499.x = _498;
                    xe_var_loop_address = _499;
                    _242 = 7168;
                    _243 = _242;
                    continue;
                }
                uvec4 _504 = uvec4(_485.yzw, 0u);
                xe_var_loop_count = _504;
                ivec4 _508 = ivec4(_488.yzw, 0);
                xe_var_loop_address = _508;
                uvec4 _509 = xe_var_loop_count;
                uint _511 = _509.x - 1u;
                ivec4 _512 = xe_var_loop_address;
                bool _513 = _511 != 0u;
                if (_513)
                {
                    uvec4 _516 = _509;
                    _516.x = _511;
                    xe_var_loop_count = _516;
                    int _520 = int(xe_uniform_bool_loop_constants.loop_constants[0].z);
                    int _521 = bitfieldExtract(_520, 16, 8);
                    int _522 = _512.x + _521;
                    ivec4 _523 = _512;
                    _523.x = _522;
                    xe_var_loop_address = _523;
                    _242 = 252;
                    _243 = _242;
                    continue;
                }
                uvec4 _527 = uvec4(_509.yzw, 0u);
                xe_var_loop_count = _527;
                ivec4 _531 = ivec4(_512.yzw, 0);
                xe_var_loop_address = _531;
                bool _532 = xe_var_predicate;
                SPIRV_CROSS_BRANCH
                if (!_532)
                {
                    vec3 _541 = abs(xe_uniform_float_constants.float_constants[0].xzw);
                    vec3 _543 = abs(xe_uniform_float_constants.float_constants[0].yxx);
                    vec3 _544 = _541 + _543;
                    float _548 = abs(xe_uniform_float_constants.float_constants[0].y);
                    bool _549 = _548 == 0.0;
                    xe_var_predicate = _549;
                    float _550 = _549 ? 0.0 : _548;
                    xe_var_previous_scalar = _550;
                    bvec3 _620 = isnan(_544);
                    bvec3 _621 = isnan(vec3(0.0));
                    vec3 _622 = max(_544, vec3(0.0));
                    vec3 _623 = mix(_622, vec3(0.0), _620);
                    vec3 _618 = mix(_623, _544, _621);
                    bvec3 _625 = isnan(_618);
                    bvec3 _626 = isnan(vec3(1.0));
                    vec3 _627 = min(_618, vec3(1.0));
                    vec3 _628 = mix(_627, vec3(1.0), _625);
                    vec3 _552 = mix(_628, _618, _626);
                    vec4 _553 = xe_var_registers[4];
                    vec4 _554 = vec4(_552.x, _553.y, _552.y, _552.z);
                    xe_var_registers[4] = _554;
                    vec4 _556 = xe_var_registers[50];
                    vec4 _557 = _556;
                    _557.x = _550;
                    vec4 _558 = _557;
                    _558.y = _550;
                    vec4 _559 = _558;
                    _559.z = _550;
                    xe_var_registers[50] = _559;
                    uint _562 = xe_uniform_fetch_constants.fetch_constants[0].x >> 2u;
                    int _563 = int(_562);
                    vec4 _565 = xe_var_registers[0];
                    float _567 = floor(_565.x);
                    int _568 = int(_567);
                    int _570 = _568 * 154;
                    int _571 = _563 + _570;
                    xe_var_vfetch_address = _571;
                    xe_var_registers[0] = vec4(0.0);
                    float _577 = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = _577;
                    uint _580 = xe_uniform_fetch_constants.fetch_constants[0].x >> 2u;
                    int _581 = int(_580);
                    xe_var_vfetch_address = _581;
                    xe_var_registers[0] = vec4(0.0);
                    break;
                }
                bool _583 = xe_var_predicate;
                SPIRV_CROSS_BRANCH
                if (!_583)
                {
                }
                break;
            }
            case 11:
            {
                uvec4 _271 = xe_var_loop_count;
                uint _273 = _271.x - 1u;
                ivec4 _274 = xe_var_loop_address;
                bool _275 = _273 != 0u;
                if (_275)
                {
                    uvec4 _278 = _271;
                    _278.x = _273;
                    xe_var_loop_count = _278;
                    int _282 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _283 = bitfieldExtract(_282, 16, 8);
                    int _284 = _274.x + _283;
                    ivec4 _285 = _274;
                    _285.x = _284;
                    xe_var_loop_address = _285;
                    _242 = 1160;
                    _243 = _242;
                    continue;
                }
                uvec4 _290 = uvec4(_271.yzw, 0u);
                xe_var_loop_count = _290;
                ivec4 _294 = ivec4(_274.yzw, 0);
                xe_var_loop_address = _294;
                uvec4 _295 = xe_var_loop_count;
                uint _297 = _295.x - 1u;
                ivec4 _298 = xe_var_loop_address;
                bool _299 = _297 != 0u;
                if (_299)
                {
                    uvec4 _302 = _295;
                    _302.x = _297;
                    xe_var_loop_count = _302;
                    int _306 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _307 = bitfieldExtract(_306, 16, 8);
                    int _308 = _298.x + _307;
                    ivec4 _309 = _298;
                    _309.x = _308;
                    xe_var_loop_address = _309;
                    _242 = 7;
                    _243 = _242;
                    continue;
                }
                uvec4 _313 = uvec4(_295.yzw, 0u);
                xe_var_loop_count = _313;
                ivec4 _317 = ivec4(_298.yzw, 0);
                xe_var_loop_address = _317;
                uvec4 _318 = xe_var_loop_count;
                uint _320 = _318.x - 1u;
                ivec4 _321 = xe_var_loop_address;
                bool _322 = _320 != 0u;
                if (_322)
                {
                    uvec4 _325 = _318;
                    _325.x = _320;
                    xe_var_loop_count = _325;
                    int _329 = int(xe_uniform_bool_loop_constants.loop_constants[2].w);
                    int _330 = bitfieldExtract(_329, 16, 8);
                    int _331 = _321.x + _330;
                    ivec4 _332 = _321;
                    _332.x = _331;
                    xe_var_loop_address = _332;
                    _242 = 7424;
                    _243 = _242;
                    continue;
                }
                uvec4 _337 = uvec4(_318.yzw, 0u);
                xe_var_loop_count = _337;
                ivec4 _341 = ivec4(_321.yzw, 0);
                xe_var_loop_address = _341;
                uvec4 _342 = xe_var_loop_count;
                uint _344 = _342.x - 1u;
                ivec4 _345 = xe_var_loop_address;
                bool _346 = _344 != 0u;
                if (_346)
                {
                    uvec4 _349 = _342;
                    _349.x = _344;
                    xe_var_loop_count = _349;
                    int _353 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _354 = bitfieldExtract(_353, 16, 8);
                    int _355 = _345.x + _354;
                    ivec4 _356 = _345;
                    _356.x = _355;
                    xe_var_loop_address = _356;
                    _242 = 252;
                    _243 = _242;
                    continue;
                }
                uvec4 _361 = uvec4(_342.yzw, 0u);
                xe_var_loop_count = _361;
                ivec4 _365 = ivec4(_345.yzw, 0);
                xe_var_loop_address = _365;
                uvec4 _366 = xe_var_loop_count;
                uint _368 = _366.x - 1u;
                ivec4 _369 = xe_var_loop_address;
                bool _370 = _368 != 0u;
                if (_370)
                {
                    uvec4 _373 = _366;
                    _373.x = _368;
                    xe_var_loop_count = _373;
                    int _377 = int(xe_uniform_bool_loop_constants.loop_constants[1].x);
                    int _378 = bitfieldExtract(_377, 16, 8);
                    int _379 = _369.x + _378;
                    ivec4 _380 = _369;
                    _380.x = _379;
                    xe_var_loop_address = _380;
                    _242 = 7936;
                    _243 = _242;
                    continue;
                }
                uvec4 _385 = uvec4(_366.yzw, 0u);
                xe_var_loop_count = _385;
                ivec4 _389 = ivec4(_369.yzw, 0);
                xe_var_loop_address = _389;
                uvec4 _390 = xe_var_loop_count;
                uint _392 = _390.x - 1u;
                ivec4 _393 = xe_var_loop_address;
                bool _394 = _392 != 0u;
                if (_394)
                {
                    uvec4 _397 = _390;
                    _397.x = _392;
                    xe_var_loop_count = _397;
                    int _401 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _402 = bitfieldExtract(_401, 16, 8);
                    int _403 = _393.x + _402;
                    ivec4 _404 = _393;
                    _404.x = _403;
                    xe_var_loop_address = _404;
                    _242 = 11;
                    _243 = _242;
                    continue;
                }
                uvec4 _408 = uvec4(_390.yzw, 0u);
                xe_var_loop_count = _408;
                ivec4 _412 = ivec4(_393.yzw, 0);
                xe_var_loop_address = _412;
                uvec4 _413 = xe_var_loop_count;
                uint _415 = _413.x - 1u;
                ivec4 _416 = xe_var_loop_address;
                bool _417 = _415 != 0u;
                if (_417)
                {
                    uvec4 _420 = _413;
                    _420.x = _415;
                    xe_var_loop_count = _420;
                    int _424 = int(xe_uniform_bool_loop_constants.loop_constants[1].y);
                    int _425 = bitfieldExtract(_424, 16, 8);
                    int _426 = _416.x + _425;
                    ivec4 _427 = _416;
                    _427.x = _426;
                    xe_var_loop_address = _427;
                    _242 = 1291;
                    _243 = _242;
                    continue;
                }
                uvec4 _432 = uvec4(_413.yzw, 0u);
                xe_var_loop_count = _432;
                ivec4 _436 = ivec4(_416.yzw, 0);
                xe_var_loop_address = _436;
                uvec4 _437 = xe_var_loop_count;
                uint _439 = _437.x - 1u;
                ivec4 _440 = xe_var_loop_address;
                bool _441 = _439 != 0u;
                if (_441)
                {
                    uvec4 _444 = _437;
                    _444.x = _439;
                    xe_var_loop_count = _444;
                    int _448 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _449 = bitfieldExtract(_448, 16, 8);
                    int _450 = _440.x + _449;
                    ivec4 _451 = _440;
                    _451.x = _450;
                    xe_var_loop_address = _451;
                    _242 = 2307;
                    _243 = _242;
                    continue;
                }
                uvec4 _456 = uvec4(_437.yzw, 0u);
                xe_var_loop_count = _456;
                ivec4 _460 = ivec4(_440.yzw, 0);
                xe_var_loop_address = _460;
                uvec4 _461 = xe_var_loop_count;
                uint _463 = _461.x - 1u;
                ivec4 _464 = xe_var_loop_address;
                bool _465 = _463 != 0u;
                if (_465)
                {
                    uvec4 _468 = _461;
                    _468.x = _463;
                    xe_var_loop_count = _468;
                    int _472 = int(xe_uniform_bool_loop_constants.loop_constants[1].z);
                    int _473 = bitfieldExtract(_472, 16, 8);
                    int _474 = _464.x + _473;
                    ivec4 _475 = _464;
                    _475.x = _474;
                    xe_var_loop_address = _475;
                    _242 = 2049;
                    _243 = _242;
                    continue;
                }
                uvec4 _480 = uvec4(_461.yzw, 0u);
                xe_var_loop_count = _480;
                ivec4 _484 = ivec4(_464.yzw, 0);
                xe_var_loop_address = _484;
                uvec4 _485 = xe_var_loop_count;
                uint _487 = _485.x - 1u;
                ivec4 _488 = xe_var_loop_address;
                bool _489 = _487 != 0u;
                if (_489)
                {
                    uvec4 _492 = _485;
                    _492.x = _487;
                    xe_var_loop_count = _492;
                    int _496 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _497 = bitfieldExtract(_496, 16, 8);
                    int _498 = _488.x + _497;
                    ivec4 _499 = _488;
                    _499.x = _498;
                    xe_var_loop_address = _499;
                    _242 = 7168;
                    _243 = _242;
                    continue;
                }
                uvec4 _504 = uvec4(_485.yzw, 0u);
                xe_var_loop_count = _504;
                ivec4 _508 = ivec4(_488.yzw, 0);
                xe_var_loop_address = _508;
                uvec4 _509 = xe_var_loop_count;
                uint _511 = _509.x - 1u;
                ivec4 _512 = xe_var_loop_address;
                bool _513 = _511 != 0u;
                if (_513)
                {
                    uvec4 _516 = _509;
                    _516.x = _511;
                    xe_var_loop_count = _516;
                    int _520 = int(xe_uniform_bool_loop_constants.loop_constants[0].z);
                    int _521 = bitfieldExtract(_520, 16, 8);
                    int _522 = _512.x + _521;
                    ivec4 _523 = _512;
                    _523.x = _522;
                    xe_var_loop_address = _523;
                    _242 = 252;
                    _243 = _242;
                    continue;
                }
                uvec4 _527 = uvec4(_509.yzw, 0u);
                xe_var_loop_count = _527;
                ivec4 _531 = ivec4(_512.yzw, 0);
                xe_var_loop_address = _531;
                bool _532 = xe_var_predicate;
                SPIRV_CROSS_BRANCH
                if (!_532)
                {
                    vec3 _541 = abs(xe_uniform_float_constants.float_constants[0].xzw);
                    vec3 _543 = abs(xe_uniform_float_constants.float_constants[0].yxx);
                    vec3 _544 = _541 + _543;
                    float _548 = abs(xe_uniform_float_constants.float_constants[0].y);
                    bool _549 = _548 == 0.0;
                    xe_var_predicate = _549;
                    float _550 = _549 ? 0.0 : _548;
                    xe_var_previous_scalar = _550;
                    bvec3 _620 = isnan(_544);
                    bvec3 _621 = isnan(vec3(0.0));
                    vec3 _622 = max(_544, vec3(0.0));
                    vec3 _623 = mix(_622, vec3(0.0), _620);
                    vec3 _618 = mix(_623, _544, _621);
                    bvec3 _625 = isnan(_618);
                    bvec3 _626 = isnan(vec3(1.0));
                    vec3 _627 = min(_618, vec3(1.0));
                    vec3 _628 = mix(_627, vec3(1.0), _625);
                    vec3 _552 = mix(_628, _618, _626);
                    vec4 _553 = xe_var_registers[4];
                    vec4 _554 = vec4(_552.x, _553.y, _552.y, _552.z);
                    xe_var_registers[4] = _554;
                    vec4 _556 = xe_var_registers[50];
                    vec4 _557 = _556;
                    _557.x = _550;
                    vec4 _558 = _557;
                    _558.y = _550;
                    vec4 _559 = _558;
                    _559.z = _550;
                    xe_var_registers[50] = _559;
                    uint _562 = xe_uniform_fetch_constants.fetch_constants[0].x >> 2u;
                    int _563 = int(_562);
                    vec4 _565 = xe_var_registers[0];
                    float _567 = floor(_565.x);
                    int _568 = int(_567);
                    int _570 = _568 * 154;
                    int _571 = _563 + _570;
                    xe_var_vfetch_address = _571;
                    xe_var_registers[0] = vec4(0.0);
                    float _577 = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = _577;
                    uint _580 = xe_uniform_fetch_constants.fetch_constants[0].x >> 2u;
                    int _581 = int(_580);
                    xe_var_vfetch_address = _581;
                    xe_var_registers[0] = vec4(0.0);
                    break;
                }
                bool _583 = xe_var_predicate;
                SPIRV_CROSS_BRANCH
                if (!_583)
                {
                }
                break;
            }
        }
        break;
    }
    uint _591 = xe_uniform_system_constants.flags & 1024u;
    bool _592 = _591 != 0u;
    float _593 = 1.0 / gl_Position.w;
    float _594 = _592 ? gl_Position.w : _593;
    uint _597 = xe_uniform_system_constants.flags & 256u;
    bool _598 = _597 != 0u;
    vec2 _599 = gl_Position.xy * _594;
    bvec2 _600 = bvec2(_598);
    vec2 _601 = mix(gl_Position.xy, _599, _600);
    uint _604 = xe_uniform_system_constants.flags & 512u;
    bool _605 = _604 != 0u;
    float _606 = gl_Position.z * _594;
    float _607 = _605 ? _606 : gl_Position.z;
    vec3 _608 = vec3(_601, _607);
    vec3 _612 = _608 * xe_uniform_system_constants.ndc_scale;
    vec3 _615 = xe_uniform_system_constants.ndc_offset * _594;
    vec3 _616 = _612 + _615;
    vec4 _617 = vec4(_616, _594);
    gl_Position = _617;
}

