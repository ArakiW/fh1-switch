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
    vec4 xe_var_registers[40];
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
    uint _174 = uint(gl_VertexIndex);
    uint _178 = (_174 != xe_uniform_system_constants.line_loop_closing_index) ? _174 : 0u;
    bool _185 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _194;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _185)
    {
        _194 = ((_178 >> 8u) & 16711935u) | ((_178 & 16711935u) << 8u);
    }
    else
    {
        _194 = _178;
    }
    uint _201;
    if (_185 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _201 = bitfieldInsert(_194 >> 16u, _194, 16, 16);
    }
    else
    {
        _201 = _194;
    }
    xe_var_registers[0].x = float(clamp((_201 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        if (xe_var_predicate)
        {
            vec2 _233 = (-abs(xe_uniform_float_constants.float_constants[1].xy)) + abs(xe_uniform_float_constants.float_constants[2].wx);
            xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[0].z)) + (-abs(xe_uniform_float_constants.float_constants[0].x));
            int _245 = xe_var_loop_address.x + 34;
            xe_var_registers[_245] = vec4(_233.x, _233.y, xe_var_registers[_245].z, xe_var_registers[_245].w);
            float _257 = -abs(xe_var_registers[39].y);
            float _260 = -abs(xe_var_registers[39].z);
            float _262 = abs(_257);
            float _263 = abs(_260);
            float _275 = -abs(xe_uniform_float_constants.float_constants[0].x);
            xe_var_previous_scalar = _275 + _275;
            int _279 = xe_var_loop_address.x + 33;
            vec4 _281 = xe_var_registers[_279];
            _281.x = (((isnan(_263) ? _262 : (isnan(_262) ? _263 : min(_262, _263))) == 0.0) ? 0.0 : (_257 * _260)) + (-abs(xe_uniform_float_constants.float_constants[0].x));
            xe_var_registers[_279] = _281;
        }
        break;
    }
    uint _288 = xe_uniform_system_constants.flags & 1024u;
    bool _289 = _288 != 0u;
    float _290 = 1.0 / gl_Position.w;
    float _291 = _289 ? gl_Position.w : _290;
    uint _294 = xe_uniform_system_constants.flags & 256u;
    bool _295 = _294 != 0u;
    vec2 _296 = gl_Position.xy * _291;
    bvec2 _297 = bvec2(_295);
    vec2 _298 = mix(gl_Position.xy, _296, _297);
    uint _301 = xe_uniform_system_constants.flags & 512u;
    bool _302 = _301 != 0u;
    float _303 = gl_Position.z * _291;
    float _304 = _302 ? _303 : gl_Position.z;
    vec3 _305 = vec3(_298, _304);
    vec3 _309 = _305 * xe_uniform_system_constants.ndc_scale;
    vec3 _312 = xe_uniform_system_constants.ndc_offset * _291;
    vec3 _313 = _309 + _312;
    vec4 _314 = vec4(_313, _291);
    gl_Position = _314;
}

