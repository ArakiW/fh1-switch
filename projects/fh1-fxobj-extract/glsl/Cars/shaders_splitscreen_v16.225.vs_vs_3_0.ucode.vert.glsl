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
    vec4 float_constants[3];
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
    vec4 xe_var_registers[33];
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
    uint _160 = uint(gl_VertexIndex);
    uint _164 = (_160 != xe_uniform_system_constants.line_loop_closing_index) ? _160 : 0u;
    bool _171 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _180;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _171)
    {
        _180 = ((_164 >> 8u) & 16711935u) | ((_164 & 16711935u) << 8u);
    }
    else
    {
        _180 = _164;
    }
    uint _187;
    if (_171 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _187 = bitfieldInsert(_180 >> 16u, _180, 16, 16);
    }
    else
    {
        _187 = _180;
    }
    xe_var_registers[0].x = float(clamp((_187 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _206;
    int _207 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_207)
        {
            case 0:
            {
                uint _213 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_213, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_213 == 0u)
                {
                    _206 = 203;
                    _207 = _206;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].y;
                    xe_var_previous_scalar = xe_var_registers[0].x + xe_var_registers[0].y;
                    if (!xe_var_predicate)
                    {
                        int _253 = xe_var_loop_address.x + 33;
                        xe_var_previous_scalar = xe_var_registers[_253].x + xe_var_registers[_253].x;
                    }
                }
                uint _261 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_261, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_261 == 0u)
                {
                    _206 = 3211;
                    _207 = _206;
                    continue;
                }
                uvec4 _275 = xe_var_loop_count;
                uint _277 = _275.x - 1u;
                ivec4 _278 = xe_var_loop_address;
                if (_277 != 0u)
                {
                    uvec4 _282 = _275;
                    _282.x = _277;
                    xe_var_loop_count = _282;
                    ivec4 _289 = _278;
                    _289.x = _278.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _289;
                    _206 = 7087;
                    _207 = _206;
                    continue;
                }
                xe_var_loop_count = uvec4(_275.yzw, 0u);
                xe_var_loop_address = ivec4(_278.yzw, 0);
                uvec4 _299 = xe_var_loop_count;
                uint _301 = _299.x - 1u;
                ivec4 _302 = xe_var_loop_address;
                if (_301 != 0u)
                {
                    uvec4 _306 = _299;
                    _306.x = _301;
                    xe_var_loop_count = _306;
                    ivec4 _313 = _302;
                    _313.x = _302.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _313;
                    _206 = 3298;
                    _207 = _206;
                    continue;
                }
                xe_var_loop_count = uvec4(_299.yzw, 0u);
                xe_var_loop_address = ivec4(_302.yzw, 0);
                uint _326 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_326, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_326 == 0u)
                {
                    _206 = 1163;
                    _207 = _206;
                    continue;
                }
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
                    _206 = 4592;
                    _207 = _206;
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
                    _380.x = _369.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _380;
                    _206 = 3247;
                    _207 = _206;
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
                    _404.x = _393.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _404;
                    _206 = 3312;
                    _207 = _206;
                    continue;
                }
                xe_var_loop_count = uvec4(_390.yzw, 0u);
                xe_var_loop_address = ivec4(_393.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _419 = xe_uniform_system_constants.flags & 1024u;
    bool _420 = _419 != 0u;
    float _421 = 1.0 / gl_Position.w;
    float _422 = _420 ? gl_Position.w : _421;
    uint _425 = xe_uniform_system_constants.flags & 256u;
    bool _426 = _425 != 0u;
    vec2 _427 = gl_Position.xy * _422;
    bvec2 _428 = bvec2(_426);
    vec2 _429 = mix(gl_Position.xy, _427, _428);
    uint _432 = xe_uniform_system_constants.flags & 512u;
    bool _433 = _432 != 0u;
    float _434 = gl_Position.z * _422;
    float _435 = _433 ? _434 : gl_Position.z;
    vec3 _436 = vec3(_429, _435);
    vec3 _440 = _436 * xe_uniform_system_constants.ndc_scale;
    vec3 _443 = xe_uniform_system_constants.ndc_offset * _422;
    vec3 _444 = _440 + _443;
    vec4 _445 = vec4(_444, _422);
    gl_Position = _445;
}

