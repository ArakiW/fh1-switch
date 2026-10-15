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
            }
            case 1:
            {
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].z & 1u) != 0u))
                {
                    break;
                }
                uvec4 _179 = xe_var_loop_count;
                uint _181 = _179.x - 1u;
                ivec4 _182 = xe_var_loop_address;
                if ((_181 != 0u) && xe_var_predicate)
                {
                    uvec4 _188 = _179;
                    _188.x = _181;
                    xe_var_loop_count = _188;
                    ivec4 _195 = _182;
                    _195.x = _182.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _195;
                    _168 = 1;
                    _169 = _168;
                    continue;
                }
                xe_var_loop_count = uvec4(_179.yzw, 0u);
                xe_var_loop_address = ivec4(_182.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u))
                {
                    break;
                }
                uvec4 _210 = xe_var_loop_count;
                uint _212 = _210.x - 1u;
                ivec4 _213 = xe_var_loop_address;
                if (!((_212 == 0u) || xe_var_predicate))
                {
                    uvec4 _219 = _210;
                    _219.x = _212;
                    xe_var_loop_count = _219;
                    ivec4 _226 = _213;
                    _226.x = _213.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[3].w), 16, 8);
                    xe_var_loop_address = _226;
                    _168 = 1318;
                    _169 = _168;
                    continue;
                }
                xe_var_loop_count = uvec4(_210.yzw, 0u);
                xe_var_loop_address = ivec4(_213.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _403 = xe_uniform_system_constants.flags & 1024u;
    bool _404 = _403 != 0u;
    float _405 = 1.0 / gl_Position.w;
    float _406 = _404 ? gl_Position.w : _405;
    uint _408 = xe_uniform_system_constants.flags & 256u;
    bool _409 = _408 != 0u;
    vec2 _410 = gl_Position.xy * _406;
    bvec2 _411 = bvec2(_409);
    vec2 _412 = mix(gl_Position.xy, _410, _411);
    uint _415 = xe_uniform_system_constants.flags & 512u;
    bool _416 = _415 != 0u;
    float _417 = gl_Position.z * _406;
    float _418 = _416 ? _417 : gl_Position.z;
    vec3 _419 = vec3(_412, _418);
    vec3 _423 = _419 * xe_uniform_system_constants.ndc_scale;
    vec3 _426 = xe_uniform_system_constants.ndc_offset * _406;
    vec3 _427 = _423 + _426;
    vec4 _428 = vec4(_427, _406);
    gl_Position = _428;
}

