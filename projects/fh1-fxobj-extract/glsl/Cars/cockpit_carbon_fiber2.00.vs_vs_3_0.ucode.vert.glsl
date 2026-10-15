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
    vec4 xe_var_registers[55];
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
    xe_var_registers[51] = vec4(0.0);
    xe_var_registers[52] = vec4(0.0);
    xe_var_registers[53] = vec4(0.0);
    xe_var_registers[54] = vec4(0.0);
    uint _204 = uint(gl_VertexIndex);
    uint _208 = (_204 != xe_uniform_system_constants.line_loop_closing_index) ? _204 : 0u;
    bool _215 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _224;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _215)
    {
        _224 = ((_208 >> 8u) & 16711935u) | ((_208 & 16711935u) << 8u);
    }
    else
    {
        _224 = _208;
    }
    uint _232;
    if (_215 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _232 = bitfieldInsert(_224 >> 16u, _224, 16, 16);
    }
    else
    {
        _232 = _224;
    }
    xe_var_registers[0].x = float(clamp((_232 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _251;
    int _252 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_252)
        {
            case 0:
            {
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[49].w + xe_uniform_float_constants.float_constants[49].x;
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 14);
                xe_var_registers[0] = vec4(xe_var_registers[0].x, vec2(0.0, 1.0).x, vec2(0.0, 1.0).x, vec2(0.0, 1.0).x);
                int _289 = xe_var_address_register + 116;
                float _296 = (-xe_uniform_float_constants.float_constants[_289].x) - (-xe_uniform_float_constants.float_constants[_289].y);
                xe_var_previous_scalar = _296;
                xe_var_registers[xe_var_loop_address.x + 46] = (-xe_uniform_float_constants.float_constants[114].yxxx) + xe_uniform_float_constants.float_constants[xe_var_address_register + 101].yyxx;
                int _303 = xe_var_loop_address.x + 52;
                vec4 _305 = xe_var_registers[_303];
                _305.x = _296;
                _305.z = _296;
                xe_var_registers[_303] = _305;
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[49].w + xe_uniform_float_constants.float_constants[49].x;
                int _316 = xe_var_loop_address.x + 82;
                xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_316].x) + (-xe_uniform_float_constants.float_constants[_316].w);
                break;
            }
        }
        break;
    }
    uint _384 = xe_uniform_system_constants.flags & 1024u;
    bool _385 = _384 != 0u;
    float _386 = 1.0 / gl_Position.w;
    float _387 = _385 ? gl_Position.w : _386;
    uint _389 = xe_uniform_system_constants.flags & 256u;
    bool _390 = _389 != 0u;
    vec2 _391 = gl_Position.xy * _387;
    bvec2 _392 = bvec2(_390);
    vec2 _393 = mix(gl_Position.xy, _391, _392);
    uint _396 = xe_uniform_system_constants.flags & 512u;
    bool _397 = _396 != 0u;
    float _398 = gl_Position.z * _387;
    float _399 = _397 ? _398 : gl_Position.z;
    vec3 _400 = vec3(_393, _399);
    vec3 _404 = _400 * xe_uniform_system_constants.ndc_scale;
    vec3 _407 = xe_uniform_system_constants.ndc_offset * _387;
    vec3 _408 = _404 + _407;
    vec4 _409 = vec4(_408, _387);
    gl_Position = _409;
}

