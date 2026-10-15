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
    vec4 float_constants[5];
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
    vec4 xe_var_registers[29];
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
    uint _152 = uint(gl_VertexIndex);
    uint _156 = (_152 != xe_uniform_system_constants.line_loop_closing_index) ? _152 : 0u;
    bool _163 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _172;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _163)
    {
        _172 = ((_156 >> 8u) & 16711935u) | ((_156 & 16711935u) << 8u);
    }
    else
    {
        _172 = _156;
    }
    uint _180;
    if (_163 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _180 = bitfieldInsert(_172 >> 16u, _172, 16, 16);
    }
    else
    {
        _180 = _172;
    }
    xe_var_registers[0].x = float(clamp((_180 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _199;
    int _200 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_200)
        {
            case 0:
            {
                uint _206 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_206, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_206 == 0u)
                {
                    _199 = 203;
                    _200 = _199;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[4].w + xe_uniform_float_constants.float_constants[4].z;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[2].w + xe_uniform_float_constants.float_constants[2].z;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[3].w + xe_uniform_float_constants.float_constants[3].w;
                    vec4 _252 = xe_var_registers[28];
                    _252.z = xe_uniform_float_constants.float_constants[0].z + xe_uniform_float_constants.float_constants[0].z;
                    xe_var_registers[28] = _252;
                }
                uint _257 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_257, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_257 == 0u)
                {
                    _199 = 3211;
                    _200 = _199;
                    continue;
                }
                uvec4 _271 = xe_var_loop_count;
                uint _273 = _271.x - 1u;
                ivec4 _274 = xe_var_loop_address;
                if (_273 != 0u)
                {
                    uvec4 _278 = _271;
                    _278.x = _273;
                    xe_var_loop_count = _278;
                    ivec4 _285 = _274;
                    _285.x = _274.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _285;
                    _199 = 7087;
                    _200 = _199;
                    continue;
                }
                xe_var_loop_count = uvec4(_271.yzw, 0u);
                xe_var_loop_address = ivec4(_274.yzw, 0);
                uint _298 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_298, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_298 == 0u)
                {
                    _199 = 1163;
                    _200 = _199;
                    continue;
                }
                uvec4 _314 = xe_var_loop_count;
                uint _316 = _314.x - 1u;
                ivec4 _317 = xe_var_loop_address;
                if (_316 != 0u)
                {
                    uvec4 _321 = _314;
                    _321.x = _316;
                    xe_var_loop_count = _321;
                    ivec4 _328 = _317;
                    _328.x = _317.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _328;
                    _199 = 4592;
                    _200 = _199;
                    continue;
                }
                xe_var_loop_count = uvec4(_314.yzw, 0u);
                xe_var_loop_address = ivec4(_317.yzw, 0);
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
                    _199 = 3247;
                    _200 = _199;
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
                    _199 = 3312;
                    _200 = _199;
                    continue;
                }
                xe_var_loop_count = uvec4(_362.yzw, 0u);
                xe_var_loop_address = ivec4(_365.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _391 = xe_uniform_system_constants.flags & 1024u;
    bool _392 = _391 != 0u;
    float _393 = 1.0 / gl_Position.w;
    float _394 = _392 ? gl_Position.w : _393;
    uint _397 = xe_uniform_system_constants.flags & 256u;
    bool _398 = _397 != 0u;
    vec2 _399 = gl_Position.xy * _394;
    bvec2 _400 = bvec2(_398);
    vec2 _401 = mix(gl_Position.xy, _399, _400);
    uint _404 = xe_uniform_system_constants.flags & 512u;
    bool _405 = _404 != 0u;
    float _406 = gl_Position.z * _394;
    float _407 = _405 ? _406 : gl_Position.z;
    vec3 _408 = vec3(_401, _407);
    vec3 _412 = _408 * xe_uniform_system_constants.ndc_scale;
    vec3 _415 = xe_uniform_system_constants.ndc_offset * _394;
    vec3 _416 = _412 + _415;
    vec4 _417 = vec4(_416, _394);
    gl_Position = _417;
}

