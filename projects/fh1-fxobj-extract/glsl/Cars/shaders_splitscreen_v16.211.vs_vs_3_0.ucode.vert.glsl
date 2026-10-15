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
    uint _115 = uint(gl_VertexIndex);
    uint _119 = (_115 != xe_uniform_system_constants.line_loop_closing_index) ? _115 : 0u;
    bool _126 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _135;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _126)
    {
        _135 = ((_119 >> 8u) & 16711935u) | ((_119 & 16711935u) << 8u);
    }
    else
    {
        _135 = _119;
    }
    uint _144;
    if (_126 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _144 = bitfieldInsert(_135 >> 16u, _135, 16, 16);
    }
    else
    {
        _144 = _135;
    }
    xe_var_registers[0].x = float(clamp((_144 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _163;
    int _164 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_164)
        {
            case 0:
            {
                uint _170 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[6].w, 0, 8);
                xe_var_loop_count = uvec4(_170, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[6].w, 8, 8)), xe_var_loop_address.xyz);
                if (_170 == 0u)
                {
                    _163 = 6912;
                    _164 = _163;
                    continue;
                }
                _163 = 1792;
                _164 = _163;
                continue;
            }
        }
        break;
    }
    uint _208 = xe_uniform_system_constants.flags & 1024u;
    bool _209 = _208 != 0u;
    float _210 = 1.0 / gl_Position.w;
    float _211 = _209 ? gl_Position.w : _210;
    uint _214 = xe_uniform_system_constants.flags & 256u;
    bool _215 = _214 != 0u;
    vec2 _216 = gl_Position.xy * _211;
    bvec2 _217 = bvec2(_215);
    vec2 _218 = mix(gl_Position.xy, _216, _217);
    uint _221 = xe_uniform_system_constants.flags & 512u;
    bool _222 = _221 != 0u;
    float _223 = gl_Position.z * _211;
    float _224 = _222 ? _223 : gl_Position.z;
    vec3 _225 = vec3(_218, _224);
    vec3 _229 = _225 * xe_uniform_system_constants.ndc_scale;
    vec3 _232 = xe_uniform_system_constants.ndc_offset * _211;
    vec3 _233 = _229 + _232;
    vec4 _234 = vec4(_233, _211);
    gl_Position = _234;
}

