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
    uint _179;
    if (_163 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _179 = bitfieldInsert(_172 >> 16u, _172, 16, 16);
    }
    else
    {
        _179 = _172;
    }
    xe_var_registers[0].x = float(clamp((_179 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _198;
    int _199 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_199)
        {
            case 0:
            {
                if (!xe_var_predicate)
                {
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 154);
                    xe_var_registers[0] = vec4(0.0);
                }
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[2].w + xe_uniform_float_constants.float_constants[2].x;
                if (!xe_var_predicate)
                {
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 154);
                    xe_var_registers[0] = vec4(0.0);
                }
                vec3 _247 = abs(xe_uniform_float_constants.float_constants[0].xyz) + abs(xe_uniform_float_constants.float_constants[0].wzy);
                vec4 _251 = xe_var_registers[24];
                float _256 = abs(xe_uniform_float_constants.float_constants[0].x) - abs(_251.y);
                xe_var_previous_scalar = _256;
                vec3 _355 = mix(mix(max(_247, vec3(0.0)), vec3(0.0), isnan(_247)), _247, isnan(vec3(0.0)));
                vec3 _260 = mix(mix(min(_355, vec3(1.0)), vec3(1.0), isnan(_355)), _355, isnan(vec3(1.0)));
                xe_var_registers[xe_var_loop_address.x] = vec4(_260.x, _260.y, _260.z, xe_var_registers[xe_var_loop_address.x].w);
                float _366 = isnan(0.0) ? _256 : (isnan(_256) ? 0.0 : max(_256, 0.0));
                vec4 _265 = xe_var_registers[28];
                _265.y = isnan(1.0) ? _366 : (isnan(_366) ? 1.0 : min(_366, 1.0));
                xe_var_registers[28] = _265;
                break;
            }
        }
        break;
    }
    uint _328 = xe_uniform_system_constants.flags & 1024u;
    bool _329 = _328 != 0u;
    float _330 = 1.0 / gl_Position.w;
    float _331 = _329 ? gl_Position.w : _330;
    uint _334 = xe_uniform_system_constants.flags & 256u;
    bool _335 = _334 != 0u;
    vec2 _336 = gl_Position.xy * _331;
    bvec2 _337 = bvec2(_335);
    vec2 _338 = mix(gl_Position.xy, _336, _337);
    uint _341 = xe_uniform_system_constants.flags & 512u;
    bool _342 = _341 != 0u;
    float _343 = gl_Position.z * _331;
    float _344 = _342 ? _343 : gl_Position.z;
    vec3 _345 = vec3(_338, _344);
    vec3 _349 = _345 * xe_uniform_system_constants.ndc_scale;
    vec3 _352 = xe_uniform_system_constants.ndc_offset * _331;
    vec3 _353 = _349 + _352;
    vec4 _354 = vec4(_353, _331);
    gl_Position = _354;
}

