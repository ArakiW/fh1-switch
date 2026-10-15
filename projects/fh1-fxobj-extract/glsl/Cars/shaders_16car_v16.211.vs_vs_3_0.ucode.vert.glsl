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
    vec4 xe_var_registers[1];
    xe_var_registers[0] = vec4(0.0);
    uint _91 = uint(gl_VertexIndex);
    uint _96 = (_91 != xe_uniform_system_constants.line_loop_closing_index) ? _91 : 0u;
    bool _103 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _112;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _103)
    {
        _112 = ((_96 >> 8u) & 16711935u) | ((_96 & 16711935u) << 8u);
    }
    else
    {
        _112 = _96;
    }
    uint _121;
    if (_103 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _121 = bitfieldInsert(_112 >> 16u, _112, 16, 16);
    }
    else
    {
        _121 = _112;
    }
    xe_var_registers[0].x = float(clamp((_121 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _143;
    int _144 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_144)
        {
            case 0:
            {
                uint _152 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[6].w, 0, 8);
                xe_var_loop_count = uvec4(_152, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[6].w, 8, 8)), xe_var_loop_address.xyz);
                if (_152 == 0u)
                {
                    _143 = 6912;
                    _144 = _143;
                    continue;
                }
                _143 = 1792;
                _144 = _143;
                continue;
            }
        }
        break;
    }
    uint _192 = xe_uniform_system_constants.flags & 1024u;
    bool _193 = _192 != 0u;
    float _194 = 1.0 / gl_Position.w;
    float _195 = _193 ? gl_Position.w : _194;
    uint _198 = xe_uniform_system_constants.flags & 256u;
    bool _199 = _198 != 0u;
    vec2 _200 = gl_Position.xy * _195;
    bvec2 _201 = bvec2(_199);
    vec2 _202 = mix(gl_Position.xy, _200, _201);
    uint _205 = xe_uniform_system_constants.flags & 512u;
    bool _206 = _205 != 0u;
    float _207 = gl_Position.z * _195;
    float _208 = _206 ? _207 : gl_Position.z;
    vec3 _209 = vec3(_202, _208);
    vec3 _214 = _209 * xe_uniform_system_constants.ndc_scale;
    vec3 _218 = xe_uniform_system_constants.ndc_offset * _195;
    vec3 _219 = _214 + _218;
    vec4 _220 = vec4(_219, _195);
    gl_Position = _220;
}

