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
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                xe_var_registers[0] = vec4(0.0);
                vec3 _224 = abs(xe_uniform_float_constants.float_constants[0].xyz) + abs(xe_uniform_float_constants.float_constants[0].yyx);
                float _229 = inversesqrt(abs(xe_uniform_float_constants.float_constants[0].y));
                float _232 = (_229 == uintBitsToFloat(0x7f800000u /* inf */)) ? 0.0 : _229;
                float _238 = uintBitsToFloat((_232 == uintBitsToFloat(0xff800000u /* -inf */)) ? 2147483648u : floatBitsToUint(_232));
                xe_var_previous_scalar = _238;
                xe_var_registers[32] = vec4(_224.x, _224.y, _224.z, xe_var_registers[32].w);
                int _245 = xe_var_loop_address.x + 36;
                float _356 = isnan(0.0) ? _238 : (isnan(_238) ? 0.0 : max(_238, 0.0));
                float _247 = isnan(1.0) ? _356 : (isnan(_356) ? 1.0 : min(_356, 1.0));
                vec4 _248 = xe_var_registers[_245];
                _248.y = _247;
                _248.z = _247;
                _248.w = _247;
                xe_var_registers[_245] = _248;
                xe_var_tfetch_lod = xe_var_registers[1].x;
                float _258 = abs(xe_uniform_float_constants.float_constants[0].y);
                bool _259 = _258 == 0.0;
                xe_var_predicate = _259;
                float _260 = _259 ? 0.0 : _258;
                xe_var_previous_scalar = _260;
                int _264 = xe_var_loop_address.x + 34;
                vec4 _266 = xe_var_registers[_264];
                _266.w = _260;
                xe_var_registers[_264] = _266;
                break;
            }
        }
        break;
    }
    uint _329 = xe_uniform_system_constants.flags & 1024u;
    bool _330 = _329 != 0u;
    float _331 = 1.0 / gl_Position.w;
    float _332 = _330 ? gl_Position.w : _331;
    uint _335 = xe_uniform_system_constants.flags & 256u;
    bool _336 = _335 != 0u;
    vec2 _337 = gl_Position.xy * _332;
    bvec2 _338 = bvec2(_336);
    vec2 _339 = mix(gl_Position.xy, _337, _338);
    uint _342 = xe_uniform_system_constants.flags & 512u;
    bool _343 = _342 != 0u;
    float _344 = gl_Position.z * _332;
    float _345 = _343 ? _344 : gl_Position.z;
    vec3 _346 = vec3(_339, _345);
    vec3 _350 = _346 * xe_uniform_system_constants.ndc_scale;
    vec3 _353 = xe_uniform_system_constants.ndc_offset * _332;
    vec3 _354 = _350 + _353;
    vec4 _355 = vec4(_354, _332);
    gl_Position = _355;
}

