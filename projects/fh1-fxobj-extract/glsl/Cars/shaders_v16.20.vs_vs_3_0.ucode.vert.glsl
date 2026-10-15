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
    vec4 xe_var_registers[35];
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
    uint _164 = uint(gl_VertexIndex);
    uint _168 = (_164 != xe_uniform_system_constants.line_loop_closing_index) ? _164 : 0u;
    bool _175 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _184;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _175)
    {
        _184 = ((_168 >> 8u) & 16711935u) | ((_168 & 16711935u) << 8u);
    }
    else
    {
        _184 = _168;
    }
    uint _192;
    if (_175 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _192 = bitfieldInsert(_184 >> 16u, _184, 16, 16);
    }
    else
    {
        _192 = _184;
    }
    xe_var_registers[0].x = float(clamp((_192 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _211;
    int _212 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_212)
        {
            case 0:
            {
                uint _218 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_218, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_218 == 0u)
                {
                    _211 = 452;
                    _212 = _211;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].z & 1073741824u) != 0u))
                {
                    int _252 = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 190);
                    xe_var_vfetch_address = _252;
                    int _254 = _252 + 98;
                    uint _260 = xe_uniform_fetch_constants.fetch_constants[0].y & 3u;
                    bool _262 = _260 == 2u;
                    uint _271;
                    if ((_260 == 1u) || _262)
                    {
                        _271 = ((xe_shared_memory.shared_memory[_254] >> 8u) & 16711935u) | ((xe_shared_memory.shared_memory[_254] & 16711935u) << 8u);
                    }
                    else
                    {
                        _271 = xe_shared_memory.shared_memory[_254];
                    }
                    uint _278;
                    if (_262 || (_260 == 3u))
                    {
                        _278 = bitfieldInsert(_271 >> 16u, _271, 16, 16);
                    }
                    else
                    {
                        _278 = _271;
                    }
                    vec2 _282 = vec2(uintBitsToFloat(_278) * 1.490116119384765625e-08, 0.0);
                    xe_var_registers[0] = vec4(_282.x, vec2(0.0, 1.0).x, _282.y, _282.y);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[72].w + xe_uniform_float_constants.float_constants[72].x;
                    if (xe_var_predicate)
                    {
                        int _297 = xe_var_loop_address.x + 190;
                        xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_297].y) + (-xe_uniform_float_constants.float_constants[_297].x);
                    }
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[41].z >> 2u) + (int(floor(xe_var_registers[37].y)) * 160);
                    int _321 = xe_var_loop_address.x + 1;
                    xe_var_registers[_321] = vec4(vec2(0.0, 1.0).x, xe_var_registers[_321].y, vec2(0.0, 1.0).x, vec2(0.0, 1.0).x);
                    break;
                }
                break;
            }
        }
        break;
    }
    uint _330 = xe_uniform_system_constants.flags & 1024u;
    bool _331 = _330 != 0u;
    float _332 = 1.0 / gl_Position.w;
    float _333 = _331 ? gl_Position.w : _332;
    uint _335 = xe_uniform_system_constants.flags & 256u;
    bool _336 = _335 != 0u;
    vec2 _337 = gl_Position.xy * _333;
    bvec2 _338 = bvec2(_336);
    vec2 _339 = mix(gl_Position.xy, _337, _338);
    uint _342 = xe_uniform_system_constants.flags & 512u;
    bool _343 = _342 != 0u;
    float _344 = gl_Position.z * _333;
    float _345 = _343 ? _344 : gl_Position.z;
    vec3 _346 = vec3(_339, _345);
    vec3 _350 = _346 * xe_uniform_system_constants.ndc_scale;
    vec3 _353 = xe_uniform_system_constants.ndc_offset * _333;
    vec3 _354 = _350 + _353;
    vec4 _355 = vec4(_354, _333);
    gl_Position = _355;
}

