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
                if (!xe_var_predicate)
                {
                    vec2 _276 = mix(xe_var_registers[xe_var_loop_address.x + 31].xx, xe_var_registers[xe_var_loop_address.x + 35].xx, greaterThan(xe_uniform_float_constants.float_constants[111].xx, vec2(0.0)));
                    int _279 = xe_var_loop_address.x + 31;
                    vec4 _281 = xe_var_registers[_279];
                    float _285 = floor(_281.x + 0.5);
                    float _434 = isnan(-256.0) ? _285 : (isnan(_285) ? (-256.0) : max(_285, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _434 : (isnan(_434) ? 255.0 : min(_434, 255.0)));
                    xe_var_previous_scalar = _281.x;
                    int _292 = xe_var_loop_address.x + 47;
                    vec2 _445 = mix(mix(max(_276, vec2(0.0)), vec2(0.0), isnan(_276)), _276, isnan(vec2(0.0)));
                    vec2 _294 = mix(mix(min(_445, vec2(1.0)), vec2(1.0), isnan(_445)), _445, isnan(vec2(1.0)));
                    xe_var_registers[_292] = vec4(xe_var_registers[_292].x, xe_var_registers[_292].y, _294.x, _294.y);
                    int _299 = xe_var_loop_address.x + 47;
                    float _456 = isnan(0.0) ? _281.x : (isnan(_281.x) ? 0.0 : max(_281.x, 0.0));
                    float _301 = isnan(1.0) ? _456 : (isnan(_456) ? 1.0 : min(_456, 1.0));
                    vec4 _302 = xe_var_registers[_299];
                    _302.y = _301;
                    _302.z = _301;
                    xe_var_registers[_299] = _302;
                }
                xe_var_registers[23] = vec4(0.0, 0.0, 1.0, fract(xe_var_registers[35].z + (-0.49853515625)));
                xe_var_registers[xe_var_loop_address.x + 22] = vec3(0.0).xyzy;
                int _320 = xe_var_address_register + 136;
                xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_320].z)) + (-abs(xe_uniform_float_constants.float_constants[_320].x));
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[49].w + xe_uniform_float_constants.float_constants[49].x;
                int _338 = xe_var_loop_address.x + 82;
                xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_338].x) + (-xe_uniform_float_constants.float_constants[_338].w);
                break;
            }
        }
        break;
    }
    uint _408 = xe_uniform_system_constants.flags & 1024u;
    bool _409 = _408 != 0u;
    float _410 = 1.0 / gl_Position.w;
    float _411 = _409 ? gl_Position.w : _410;
    uint _413 = xe_uniform_system_constants.flags & 256u;
    bool _414 = _413 != 0u;
    vec2 _415 = gl_Position.xy * _411;
    bvec2 _416 = bvec2(_414);
    vec2 _417 = mix(gl_Position.xy, _415, _416);
    uint _420 = xe_uniform_system_constants.flags & 512u;
    bool _421 = _420 != 0u;
    float _422 = gl_Position.z * _411;
    float _423 = _421 ? _422 : gl_Position.z;
    vec3 _424 = vec3(_417, _423);
    vec3 _428 = _424 * xe_uniform_system_constants.ndc_scale;
    vec3 _431 = xe_uniform_system_constants.ndc_offset * _411;
    vec3 _432 = _428 + _431;
    vec4 _433 = vec4(_432, _411);
    gl_Position = _433;
}

