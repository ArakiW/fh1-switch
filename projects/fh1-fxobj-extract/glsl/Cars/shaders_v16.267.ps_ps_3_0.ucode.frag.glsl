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
precision mediump float;
precision highp int;

layout(binding = 0, std140) uniform XeSystemConstants {
uint flags;
uint vertex_index_load_address;
uint vertex_index_endian;
uint line_loop_closing_index;
int vertex_base_index;
uint vertex_index_reset;
uint compute_memexport_vertex_count;
highp vec4 user_clip_planes[6];
uint vertex_index_min;
uint vertex_index_max;
highp vec3 ndc_scale;
highp float point_vertex_diameter_min;
highp vec3 ndc_offset;
highp float point_vertex_diameter_max;
highp vec2 point_constant_diameter;
highp vec2 point_screen_diameter_to_ndc_radius;
uint textures_resolution_scaled;
uvec4 texture_swizzled_signs[2];
uvec4 texture_swizzles[4];
highp float alpha_test_reference;
uint alpha_to_mask;
uint edram_32bpp_tile_pitch_dwords_scaled;
uint edram_depth_base_dwords_scaled;
highp vec4 color_exp_bias;
highp float edram_poly_offset_front_scale;
highp float edram_poly_offset_back_scale;
highp float edram_poly_offset_front_offset;
highp float edram_poly_offset_back_offset;
uvec2 edram_stencil_front;
uvec2 edram_stencil_back;
uvec4 edram_rt_base_dwords_scaled;
uvec4 edram_rt_format_flags;
uvec4 edram_rt_blend_factors_ops;
uvec4 edram_rt_keep_mask[2];
highp vec4 edram_rt_clamp[4];
highp vec4 edram_blend_constant;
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
    highp float xe_var_previous_scalar = 0.0;
    int xe_var_vfetch_address = 0;
    highp float xe_var_tfetch_lod = 0.0;
    highp vec3 xe_var_tfetch_gradients_h = vec3(0.0);
    highp vec3 xe_var_tfetch_gradients_v = vec3(0.0);
    int _83;
    int _84 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_84)
        {
            case 0:
            {
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 65536u) != 0u))
                {
                    _83 = 1803;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    _83 = 1287;
                    _84 = _83;
                    continue;
                }
                break;
            }
            case 7:
            {
                break;
            }
            case 27:
            {
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 4u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 4u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    break;
                }
                uvec4 _235 = xe_var_loop_count;
                uint _237 = _235.x - 1u;
                ivec4 _238 = xe_var_loop_address;
                if (_237 != 0u)
                {
                    uvec4 _242 = _235;
                    _242.x = _237;
                    xe_var_loop_count = _242;
                    ivec4 _249 = _238;
                    _249.x = _238.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].z), 16, 8);
                    xe_var_loop_address = _249;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_235.yzw, 0u);
                xe_var_loop_address = ivec4(_238.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    _83 = 1289;
                    _84 = _83;
                    continue;
                }
                uint _269 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].y, 0, 8);
                xe_var_loop_count = uvec4(_269, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].y, 8, 8)), xe_var_loop_address.xyz);
                if (_269 == 0u)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u) != 0u)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u) != 0u)
                {
                    break;
                }
                uvec4 _299 = xe_var_loop_count;
                uint _301 = _299.x - 1u;
                ivec4 _302 = xe_var_loop_address;
                if ((_301 != 0u) && xe_var_predicate)
                {
                    uvec4 _308 = _299;
                    _308.x = _301;
                    xe_var_loop_count = _308;
                    ivec4 _315 = _302;
                    _315.x = _302.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].w), 16, 8);
                    xe_var_loop_address = _315;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_299.yzw, 0u);
                xe_var_loop_address = ivec4(_302.yzw, 0);
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 131072u) != 0u)
                {
                    _83 = 7;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uvec4 _335 = xe_var_loop_count;
                uint _337 = _335.x - 1u;
                ivec4 _338 = xe_var_loop_address;
                if ((_337 != 0u) && xe_var_predicate)
                {
                    uvec4 _344 = _335;
                    _344.x = _337;
                    xe_var_loop_count = _344;
                    ivec4 _351 = _338;
                    _351.x = _338.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].x), 16, 8);
                    xe_var_loop_address = _351;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_335.yzw, 0u);
                xe_var_loop_address = ivec4(_338.yzw, 0);
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].z & 2u) != 0u)
                {
                    break;
                }
                break;
            }
        }
        break;
    }
}

