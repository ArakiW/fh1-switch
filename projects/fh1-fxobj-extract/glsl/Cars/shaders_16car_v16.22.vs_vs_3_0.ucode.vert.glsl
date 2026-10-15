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
    int _88;
    int _89 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_89)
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
                uvec4 _102 = xe_var_loop_count;
                uint _104 = _102.x - 1u;
                ivec4 _105 = xe_var_loop_address;
                if ((_104 != 0u) && xe_var_predicate)
                {
                    uvec4 _111 = _102;
                    _111.x = _104;
                    xe_var_loop_count = _111;
                    ivec4 _120 = _105;
                    _120.x = _105.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _120;
                    _88 = 1;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_102.yzw, 0u);
                xe_var_loop_address = ivec4(_105.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u))
                {
                    break;
                }
                uvec4 _135 = xe_var_loop_count;
                uint _137 = _135.x - 1u;
                ivec4 _138 = xe_var_loop_address;
                if (!((_137 == 0u) || xe_var_predicate))
                {
                    uvec4 _144 = _135;
                    _144.x = _137;
                    xe_var_loop_count = _144;
                    ivec4 _152 = _138;
                    _152.x = _138.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[3].w), 16, 8);
                    xe_var_loop_address = _152;
                    _88 = 1318;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_135.yzw, 0u);
                xe_var_loop_address = ivec4(_138.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _285 = xe_uniform_system_constants.flags & 1024u;
    bool _286 = _285 != 0u;
    float _287 = 1.0 / gl_Position.w;
    float _288 = _286 ? gl_Position.w : _287;
    uint _291 = xe_uniform_system_constants.flags & 256u;
    bool _292 = _291 != 0u;
    vec2 _293 = gl_Position.xy * _288;
    bvec2 _294 = bvec2(_292);
    vec2 _295 = mix(gl_Position.xy, _293, _294);
    uint _298 = xe_uniform_system_constants.flags & 512u;
    bool _299 = _298 != 0u;
    float _300 = gl_Position.z * _288;
    float _301 = _299 ? _300 : gl_Position.z;
    vec3 _302 = vec3(_295, _301);
    vec3 _307 = _302 * xe_uniform_system_constants.ndc_scale;
    vec3 _311 = xe_uniform_system_constants.ndc_offset * _288;
    vec3 _312 = _307 + _311;
    vec4 _313 = vec4(_312, _288);
    gl_Position = _313;
}

