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
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 64u) != 0u)
                {
                    _83 = 768;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u) != 0u))
                {
                    _83 = 5;
                    _84 = _83;
                    continue;
                }
                uint _108 = xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u;
                bool _109 = _108 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_109)
                {
                    _83 = 3;
                    _84 = _83;
                    continue;
                }
                uint _117 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _118 = _117 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_118)
                {
                    break;
                }
                uint _123 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _124 = _123 != 0u;
                SPIRV_CROSS_BRANCH
                if (_124)
                {
                    _83 = 1283;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _133 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _134 = _133 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_134)
                {
                    break;
                }
                uint _139 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _140 = _139 != 0u;
                SPIRV_CROSS_BRANCH
                if (_140)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _149 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _150 = _149 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_150)
                {
                    break;
                }
                uint _156 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _157 = _156 != 0u;
                SPIRV_CROSS_BRANCH
                if (_157)
                {
                    _83 = 1288;
                    _84 = _83;
                    continue;
                }
                uint _164 = xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u;
                bool _165 = _164 != 0u;
                SPIRV_CROSS_BRANCH
                if (_165)
                {
                    break;
                }
                uint _171 = xe_uniform_bool_loop_constants.bool_constants[0].x & 134217728u;
                bool _172 = _171 != 0u;
                SPIRV_CROSS_BRANCH
                if (_172)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                uint _178 = xe_uniform_bool_loop_constants.bool_constants[0].z & 131072u;
                bool _179 = _178 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_179)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _184 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _185 = _184 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_185)
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _194 = xe_uniform_bool_loop_constants.bool_constants[0].y & 131072u;
                bool _195 = _194 != 0u;
                SPIRV_CROSS_BRANCH
                if (_195)
                {
                    _83 = 1287;
                    _84 = _83;
                    continue;
                }
                uint _201 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _202 = _201 != 0u;
                SPIRV_CROSS_BRANCH
                if (_202)
                {
                    break;
                }
                uint _208 = xe_uniform_bool_loop_constants.bool_constants[0].w & 65536u;
                bool _209 = _208 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_209)
                {
                    _83 = 1282;
                    _84 = _83;
                    continue;
                }
                uint _215 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _216 = _215 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_216)
                {
                    break;
                }
                uint _221 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _222 = _221 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_222)
                {
                    break;
                }
                uint _227 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _228 = _227 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_228)
                {
                    break;
                }
                uint _233 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _234 = _233 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_234)
                {
                    _83 = 1283;
                    _84 = _83;
                    continue;
                }
                break;
            }
            case 3:
            {
                uint _108 = xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u;
                bool _109 = _108 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_109)
                {
                    _83 = 3;
                    _84 = _83;
                    continue;
                }
                uint _117 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _118 = _117 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_118)
                {
                    break;
                }
                uint _123 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _124 = _123 != 0u;
                SPIRV_CROSS_BRANCH
                if (_124)
                {
                    _83 = 1283;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _133 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _134 = _133 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_134)
                {
                    break;
                }
                uint _139 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _140 = _139 != 0u;
                SPIRV_CROSS_BRANCH
                if (_140)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _149 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _150 = _149 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_150)
                {
                    break;
                }
                uint _156 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _157 = _156 != 0u;
                SPIRV_CROSS_BRANCH
                if (_157)
                {
                    _83 = 1288;
                    _84 = _83;
                    continue;
                }
                uint _164 = xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u;
                bool _165 = _164 != 0u;
                SPIRV_CROSS_BRANCH
                if (_165)
                {
                    break;
                }
                uint _171 = xe_uniform_bool_loop_constants.bool_constants[0].x & 134217728u;
                bool _172 = _171 != 0u;
                SPIRV_CROSS_BRANCH
                if (_172)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                uint _178 = xe_uniform_bool_loop_constants.bool_constants[0].z & 131072u;
                bool _179 = _178 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_179)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _184 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _185 = _184 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_185)
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _194 = xe_uniform_bool_loop_constants.bool_constants[0].y & 131072u;
                bool _195 = _194 != 0u;
                SPIRV_CROSS_BRANCH
                if (_195)
                {
                    _83 = 1287;
                    _84 = _83;
                    continue;
                }
                uint _201 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _202 = _201 != 0u;
                SPIRV_CROSS_BRANCH
                if (_202)
                {
                    break;
                }
                uint _208 = xe_uniform_bool_loop_constants.bool_constants[0].w & 65536u;
                bool _209 = _208 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_209)
                {
                    _83 = 1282;
                    _84 = _83;
                    continue;
                }
                uint _215 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _216 = _215 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_216)
                {
                    break;
                }
                uint _221 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _222 = _221 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_222)
                {
                    break;
                }
                uint _227 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _228 = _227 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_228)
                {
                    break;
                }
                uint _233 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _234 = _233 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_234)
                {
                    _83 = 1283;
                    _84 = _83;
                    continue;
                }
                break;
            }
            case 5:
            {
                uint _117 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _118 = _117 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_118)
                {
                    break;
                }
                uint _123 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _124 = _123 != 0u;
                SPIRV_CROSS_BRANCH
                if (_124)
                {
                    _83 = 1283;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _133 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _134 = _133 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_134)
                {
                    break;
                }
                uint _139 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _140 = _139 != 0u;
                SPIRV_CROSS_BRANCH
                if (_140)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _149 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _150 = _149 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_150)
                {
                    break;
                }
                uint _156 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _157 = _156 != 0u;
                SPIRV_CROSS_BRANCH
                if (_157)
                {
                    _83 = 1288;
                    _84 = _83;
                    continue;
                }
                uint _164 = xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u;
                bool _165 = _164 != 0u;
                SPIRV_CROSS_BRANCH
                if (_165)
                {
                    break;
                }
                uint _171 = xe_uniform_bool_loop_constants.bool_constants[0].x & 134217728u;
                bool _172 = _171 != 0u;
                SPIRV_CROSS_BRANCH
                if (_172)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                uint _178 = xe_uniform_bool_loop_constants.bool_constants[0].z & 131072u;
                bool _179 = _178 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_179)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _184 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _185 = _184 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_185)
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _194 = xe_uniform_bool_loop_constants.bool_constants[0].y & 131072u;
                bool _195 = _194 != 0u;
                SPIRV_CROSS_BRANCH
                if (_195)
                {
                    _83 = 1287;
                    _84 = _83;
                    continue;
                }
                uint _201 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _202 = _201 != 0u;
                SPIRV_CROSS_BRANCH
                if (_202)
                {
                    break;
                }
                uint _208 = xe_uniform_bool_loop_constants.bool_constants[0].w & 65536u;
                bool _209 = _208 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_209)
                {
                    _83 = 1282;
                    _84 = _83;
                    continue;
                }
                uint _215 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _216 = _215 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_216)
                {
                    break;
                }
                uint _221 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _222 = _221 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_222)
                {
                    break;
                }
                uint _227 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _228 = _227 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_228)
                {
                    break;
                }
                uint _233 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _234 = _233 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_234)
                {
                    _83 = 1283;
                    _84 = _83;
                    continue;
                }
                break;
            }
        }
        break;
    }
}

