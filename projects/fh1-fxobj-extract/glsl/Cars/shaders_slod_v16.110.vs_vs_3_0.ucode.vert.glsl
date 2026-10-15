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
    vec4 float_constants[1];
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
    vec4 xe_var_registers[1];
    xe_var_registers[0] = vec4(0.0);
    uint _95 = uint(gl_VertexIndex);
    uint _100 = (_95 != xe_uniform_system_constants.line_loop_closing_index) ? _95 : 0u;
    bool _107 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _116;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _107)
    {
        _116 = ((_100 >> 8u) & 16711935u) | ((_100 & 16711935u) << 8u);
    }
    else
    {
        _116 = _100;
    }
    uint _125;
    if (_107 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _125 = bitfieldInsert(_116 >> 16u, _116, 16, 16);
    }
    else
    {
        _125 = _116;
    }
    xe_var_registers[0].x = float(clamp((_125 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _147;
    int _148 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_148)
        {
            case 0:
            {
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 136);
                xe_var_registers[0] = vec4(0.0);
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                int _181 = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u) + (int(floor(xe_var_registers[0].x)) * 187);
                xe_var_vfetch_address = _181;
                int _183 = _181 + 126;
                uint _190 = xe_uniform_fetch_constants.fetch_constants[0].y & 3u;
                bool _192 = _190 == 2u;
                uint _201;
                if ((_190 == 1u) || _192)
                {
                    _201 = ((xe_shared_memory.shared_memory[_183] >> 8u) & 16711935u) | ((xe_shared_memory.shared_memory[_183] & 16711935u) << 8u);
                }
                else
                {
                    _201 = xe_shared_memory.shared_memory[_183];
                }
                uint _208;
                if (_192 || (_190 == 3u))
                {
                    _208 = bitfieldInsert(_201 >> 16u, _201, 16, 16);
                }
                else
                {
                    _208 = _201;
                }
                vec3 _212 = vec3(float(_208) * 4194304.0, vec2(0.0));
                xe_var_registers[0] = vec4(_212.y, _212.x, _212.z, vec2(0.0, 1.0).x);
                break;
            }
        }
        break;
    }
    uint _276 = xe_uniform_system_constants.flags & 1024u;
    bool _277 = _276 != 0u;
    float _278 = 1.0 / gl_Position.w;
    float _279 = _277 ? gl_Position.w : _278;
    uint _282 = xe_uniform_system_constants.flags & 256u;
    bool _283 = _282 != 0u;
    vec2 _284 = gl_Position.xy * _279;
    bvec2 _285 = bvec2(_283);
    vec2 _286 = mix(gl_Position.xy, _284, _285);
    uint _289 = xe_uniform_system_constants.flags & 512u;
    bool _290 = _289 != 0u;
    float _291 = gl_Position.z * _279;
    float _292 = _290 ? _291 : gl_Position.z;
    vec3 _293 = vec3(_286, _292);
    vec3 _298 = _293 * xe_uniform_system_constants.ndc_scale;
    vec3 _302 = xe_uniform_system_constants.ndc_offset * _279;
    vec3 _303 = _298 + _302;
    vec4 _304 = vec4(_303, _279);
    gl_Position = _304;
}

