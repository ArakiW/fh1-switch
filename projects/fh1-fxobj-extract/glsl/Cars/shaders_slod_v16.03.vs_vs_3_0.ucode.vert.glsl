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
    vec4 xe_var_registers[13];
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
    uint _120 = uint(gl_VertexIndex);
    uint _124 = (_120 != xe_uniform_system_constants.line_loop_closing_index) ? _120 : 0u;
    bool _131 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _140;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _131)
    {
        _140 = ((_124 >> 8u) & 16711935u) | ((_124 & 16711935u) << 8u);
    }
    else
    {
        _140 = _124;
    }
    uint _149;
    if (_131 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _149 = bitfieldInsert(_140 >> 16u, _140, 16, 16);
    }
    else
    {
        _149 = _140;
    }
    xe_var_registers[0].x = float(clamp((_149 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _168;
    int _169 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_169)
        {
            case 0:
            {
                xe_var_tfetch_gradients_v = xe_var_registers[12].xxx;
                int _177 = xe_var_address_register + 240;
                xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_177].x) + (-xe_uniform_float_constants.float_constants[_177].z);
                break;
            }
            case 27:
            {
                float _237 = -xe_var_registers[xe_var_loop_address.x + 35].x;
                xe_var_previous_scalar = _237 + _237;
                float _252 = abs(xe_uniform_float_constants.float_constants[48].y);
                bool _253 = _252 == 0.0;
                xe_var_predicate = _253;
                xe_var_previous_scalar = _253 ? 0.0 : _252;
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                vec2 _267 = trunc(xe_var_registers[xe_var_loop_address.x + 58].wy);
                bool _275 = (-xe_uniform_float_constants.float_constants[xe_var_address_register + 192].x) > 0.0;
                xe_var_predicate = _275;
                float _276 = _275 ? 0.0 : 1.0;
                xe_var_previous_scalar = _276;
                int _280 = xe_var_loop_address.x + 45;
                xe_var_registers[_280] = vec4(_267.x, _267.y, xe_var_registers[_280].z, xe_var_registers[_280].w);
                int _287 = xe_var_loop_address.x + 31;
                vec4 _289 = xe_var_registers[_287];
                _289.x = _276;
                _289.y = _276;
                _289.z = _276;
                xe_var_registers[_287] = _289;
                break;
            }
        }
        break;
    }
    uint _347 = xe_uniform_system_constants.flags & 1024u;
    bool _348 = _347 != 0u;
    float _349 = 1.0 / gl_Position.w;
    float _350 = _348 ? gl_Position.w : _349;
    uint _352 = xe_uniform_system_constants.flags & 256u;
    bool _353 = _352 != 0u;
    vec2 _354 = gl_Position.xy * _350;
    bvec2 _355 = bvec2(_353);
    vec2 _356 = mix(gl_Position.xy, _354, _355);
    uint _359 = xe_uniform_system_constants.flags & 512u;
    bool _360 = _359 != 0u;
    float _361 = gl_Position.z * _350;
    float _362 = _360 ? _361 : gl_Position.z;
    vec3 _363 = vec3(_356, _362);
    vec3 _367 = _363 * xe_uniform_system_constants.ndc_scale;
    vec3 _370 = xe_uniform_system_constants.ndc_offset * _350;
    vec3 _371 = _367 + _370;
    vec4 _372 = vec4(_371, _350);
    gl_Position = _372;
}

