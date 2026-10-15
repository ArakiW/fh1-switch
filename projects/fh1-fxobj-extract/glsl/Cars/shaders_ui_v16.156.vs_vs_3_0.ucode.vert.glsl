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
    vec4 xe_var_registers[1];
    xe_var_registers[0] = vec4(0.0);
    uint _96 = uint(gl_VertexIndex);
    uint _101 = (_96 != xe_uniform_system_constants.line_loop_closing_index) ? _96 : 0u;
    bool _108 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _117;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _108)
    {
        _117 = ((_101 >> 8u) & 16711935u) | ((_101 & 16711935u) << 8u);
    }
    else
    {
        _117 = _101;
    }
    uint _125;
    if (_108 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _125 = bitfieldInsert(_117 >> 16u, _117, 16, 16);
    }
    else
    {
        _125 = _117;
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
                xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                xe_var_registers[0] = vec4(0.0);
                vec2 _189 = abs(xe_uniform_float_constants.float_constants[2].xz);
                vec2 _190 = abs(xe_var_registers[xe_var_loop_address.x + 50].zx);
                float _200 = floor(xe_uniform_float_constants.float_constants[1].y);
                float _302 = isnan(-256.0) ? _200 : (isnan(_200) ? (-256.0) : max(_200, -256.0));
                xe_var_address_register = int(isnan(255.0) ? _302 : (isnan(_302) ? 255.0 : min(_302, 255.0)));
                xe_var_previous_scalar = (xe_uniform_float_constants.float_constants[1].y >= xe_uniform_float_constants.float_constants[1].x) ? xe_uniform_float_constants.float_constants[1].y : xe_uniform_float_constants.float_constants[1].x;
                break;
            }
        }
        break;
    }
    uint _268 = xe_uniform_system_constants.flags & 1024u;
    bool _269 = _268 != 0u;
    float _270 = 1.0 / gl_Position.w;
    float _271 = _269 ? gl_Position.w : _270;
    uint _274 = xe_uniform_system_constants.flags & 256u;
    bool _275 = _274 != 0u;
    vec2 _276 = gl_Position.xy * _271;
    bvec2 _277 = bvec2(_275);
    vec2 _278 = mix(gl_Position.xy, _276, _277);
    uint _281 = xe_uniform_system_constants.flags & 512u;
    bool _282 = _281 != 0u;
    float _283 = gl_Position.z * _271;
    float _284 = _282 ? _283 : gl_Position.z;
    vec3 _285 = vec3(_278, _284);
    vec3 _290 = _285 * xe_uniform_system_constants.ndc_scale;
    vec3 _294 = xe_uniform_system_constants.ndc_offset * _271;
    vec3 _295 = _290 + _294;
    vec4 _296 = vec4(_295, _271);
    gl_Position = _296;
}

