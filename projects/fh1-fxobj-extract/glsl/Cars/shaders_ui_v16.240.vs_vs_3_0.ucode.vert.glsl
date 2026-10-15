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
    vec4 float_constants[4];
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
    vec4 xe_var_registers[20];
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
    uint _133 = uint(gl_VertexIndex);
    uint _137 = (_133 != xe_uniform_system_constants.line_loop_closing_index) ? _133 : 0u;
    bool _144 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _153;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _144)
    {
        _153 = ((_137 >> 8u) & 16711935u) | ((_137 & 16711935u) << 8u);
    }
    else
    {
        _153 = _137;
    }
    uint _161;
    if (_144 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _161 = bitfieldInsert(_153 >> 16u, _153, 16, 16);
    }
    else
    {
        _161 = _153;
    }
    xe_var_registers[0].x = float(clamp((_161 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _180;
    int _181 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_181)
        {
            case 0:
            {
                uint _187 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_187, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_187 == 0u)
                {
                    _180 = 203;
                    _181 = _180;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    vec2 _217 = xe_uniform_float_constants.float_constants[0].xy + xe_uniform_float_constants.float_constants[0].yy;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[3].z + xe_uniform_float_constants.float_constants[3].y;
                    int _225 = xe_var_loop_address.x + 7;
                    xe_var_registers[_225] = vec4(_217.x, _217.y, xe_var_registers[_225].z, xe_var_registers[_225].w);
                    vec2 _235 = xe_uniform_float_constants.float_constants[0].xy + xe_uniform_float_constants.float_constants[0].yy;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[3].z + xe_uniform_float_constants.float_constants[3].z;
                    int _242 = xe_var_loop_address.x + 7;
                    xe_var_registers[_242] = vec4(_235.x, _235.y, xe_var_registers[_242].z, xe_var_registers[_242].w);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[2].w + xe_uniform_float_constants.float_constants[2].z;
                    vec4 _259 = xe_var_registers[19];
                    _259.y = xe_uniform_float_constants.float_constants[1].y + xe_uniform_float_constants.float_constants[0].y;
                    xe_var_registers[19] = _259;
                }
                uint _264 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_264, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_264 == 0u)
                {
                    _180 = 3211;
                    _181 = _180;
                    continue;
                }
                uvec4 _278 = xe_var_loop_count;
                uint _280 = _278.x - 1u;
                ivec4 _281 = xe_var_loop_address;
                if (_280 != 0u)
                {
                    uvec4 _285 = _278;
                    _285.x = _280;
                    xe_var_loop_count = _285;
                    ivec4 _292 = _281;
                    _292.x = _281.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _292;
                    _180 = 7087;
                    _181 = _180;
                    continue;
                }
                xe_var_loop_count = uvec4(_278.yzw, 0u);
                xe_var_loop_address = ivec4(_281.yzw, 0);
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
                    _180 = 3298;
                    _181 = _180;
                    continue;
                }
                xe_var_loop_count = uvec4(_302.yzw, 0u);
                xe_var_loop_address = ivec4(_305.yzw, 0);
                uint _329 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_329, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_329 == 0u)
                {
                    _180 = 1163;
                    _181 = _180;
                    continue;
                }
                uvec4 _345 = xe_var_loop_count;
                uint _347 = _345.x - 1u;
                ivec4 _348 = xe_var_loop_address;
                if (_347 != 0u)
                {
                    uvec4 _352 = _345;
                    _352.x = _347;
                    xe_var_loop_count = _352;
                    ivec4 _359 = _348;
                    _359.x = _348.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _359;
                    _180 = 4592;
                    _181 = _180;
                    continue;
                }
                xe_var_loop_count = uvec4(_345.yzw, 0u);
                xe_var_loop_address = ivec4(_348.yzw, 0);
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
                    _180 = 3247;
                    _181 = _180;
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
                    _180 = 3312;
                    _181 = _180;
                    continue;
                }
                xe_var_loop_count = uvec4(_393.yzw, 0u);
                xe_var_loop_address = ivec4(_396.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _422 = xe_uniform_system_constants.flags & 1024u;
    bool _423 = _422 != 0u;
    float _424 = 1.0 / gl_Position.w;
    float _425 = _423 ? gl_Position.w : _424;
    uint _428 = xe_uniform_system_constants.flags & 256u;
    bool _429 = _428 != 0u;
    vec2 _430 = gl_Position.xy * _425;
    bvec2 _431 = bvec2(_429);
    vec2 _432 = mix(gl_Position.xy, _430, _431);
    uint _435 = xe_uniform_system_constants.flags & 512u;
    bool _436 = _435 != 0u;
    float _437 = gl_Position.z * _425;
    float _438 = _436 ? _437 : gl_Position.z;
    vec3 _439 = vec3(_432, _438);
    vec3 _443 = _439 * xe_uniform_system_constants.ndc_scale;
    vec3 _446 = xe_uniform_system_constants.ndc_offset * _425;
    vec3 _447 = _443 + _446;
    vec4 _448 = vec4(_447, _425);
    gl_Position = _448;
}

