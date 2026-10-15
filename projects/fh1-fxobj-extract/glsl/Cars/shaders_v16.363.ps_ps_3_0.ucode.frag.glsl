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
                    _83 = 771;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u)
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
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    break;
                }
                uint _125 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[7].y, 0, 8);
                xe_var_loop_count = uvec4(_125, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[7].y, 8, 8)), xe_var_loop_address.xyz);
                if (_125 == 0u)
                {
                    _83 = 1287;
                    _84 = _83;
                    continue;
                }
                uvec4 _141 = xe_var_loop_count;
                uint _143 = _141.x - 1u;
                ivec4 _144 = xe_var_loop_address;
                if ((_143 != 0u) && xe_var_predicate)
                {
                    uvec4 _150 = _141;
                    _150.x = _143;
                    xe_var_loop_count = _150;
                    ivec4 _158 = _144;
                    _158.x = _144.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].z), 16, 8);
                    xe_var_loop_address = _158;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_141.yzw, 0u);
                xe_var_loop_address = ivec4(_144.yzw, 0);
                uvec4 _168 = xe_var_loop_count;
                uint _170 = _168.x - 1u;
                ivec4 _171 = xe_var_loop_address;
                if ((_170 != 0u) && xe_var_predicate)
                {
                    uvec4 _177 = _168;
                    _177.x = _170;
                    xe_var_loop_count = _177;
                    ivec4 _185 = _171;
                    _185.x = _171.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[6].y), 16, 8);
                    xe_var_loop_address = _185;
                    _83 = 1472;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_168.yzw, 0u);
                xe_var_loop_address = ivec4(_171.yzw, 0);
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].y & 131072u) != 0u)
                {
                    _83 = 518;
                    _84 = _83;
                    continue;
                }
                uint _206 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _207 = _206 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_207)
                {
                }
                uint _212 = xe_uniform_bool_loop_constants.bool_constants[0].z & 64u;
                bool _213 = _212 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_213)
                {
                    _83 = 261;
                    _84 = _83;
                    continue;
                }
                uint _219 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _220 = _219 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_220)
                {
                    break;
                }
                uint _227 = xe_uniform_bool_loop_constants.bool_constants[0].w & 4096u;
                bool _228 = _227 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_228)
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                uint _234 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _235 = _234 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_235)
                {
                    break;
                }
                uint _240 = xe_uniform_bool_loop_constants.bool_constants[1].x & 131072u;
                bool _241 = _240 != 0u;
                SPIRV_CROSS_BRANCH
                if (_241)
                {
                    _83 = 1281;
                    _84 = _83;
                    continue;
                }
                uint _247 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _248 = _247 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_248)
                {
                }
                uint _253 = xe_uniform_bool_loop_constants.bool_constants[0].z & 64u;
                bool _254 = _253 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_254)
                {
                    _83 = 257;
                    _84 = _83;
                    continue;
                }
                uint _260 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _261 = _260 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_261)
                {
                    break;
                }
                uint _266 = xe_uniform_bool_loop_constants.bool_constants[1].z & 1u;
                bool _267 = _266 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_267)
                {
                    break;
                }
                uint _272 = xe_uniform_bool_loop_constants.bool_constants[0].w & 4096u;
                bool _273 = _272 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_273)
                {
                    _83 = 1282;
                    _84 = _83;
                    continue;
                }
                uint _279 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _280 = _279 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_280)
                {
                    break;
                }
                uint _285 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _286 = _285 != 0u;
                SPIRV_CROSS_BRANCH
                if (_286)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _292 = xe_uniform_bool_loop_constants.bool_constants[0].x & 4u;
                bool _293 = _292 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_293)
                {
                    _83 = 190;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                break;
            }
            case 27:
            {
                uint _206 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _207 = _206 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_207)
                {
                }
                uint _212 = xe_uniform_bool_loop_constants.bool_constants[0].z & 64u;
                bool _213 = _212 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_213)
                {
                    _83 = 261;
                    _84 = _83;
                    continue;
                }
                uint _219 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _220 = _219 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_220)
                {
                    break;
                }
                uint _227 = xe_uniform_bool_loop_constants.bool_constants[0].w & 4096u;
                bool _228 = _227 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_228)
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                uint _234 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _235 = _234 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_235)
                {
                    break;
                }
                uint _240 = xe_uniform_bool_loop_constants.bool_constants[1].x & 131072u;
                bool _241 = _240 != 0u;
                SPIRV_CROSS_BRANCH
                if (_241)
                {
                    _83 = 1281;
                    _84 = _83;
                    continue;
                }
                uint _247 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _248 = _247 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_248)
                {
                }
                uint _253 = xe_uniform_bool_loop_constants.bool_constants[0].z & 64u;
                bool _254 = _253 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_254)
                {
                    _83 = 257;
                    _84 = _83;
                    continue;
                }
                uint _260 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _261 = _260 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_261)
                {
                    break;
                }
                uint _266 = xe_uniform_bool_loop_constants.bool_constants[1].z & 1u;
                bool _267 = _266 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_267)
                {
                    break;
                }
                uint _272 = xe_uniform_bool_loop_constants.bool_constants[0].w & 4096u;
                bool _273 = _272 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_273)
                {
                    _83 = 1282;
                    _84 = _83;
                    continue;
                }
                uint _279 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _280 = _279 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_280)
                {
                    break;
                }
                uint _285 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _286 = _285 != 0u;
                SPIRV_CROSS_BRANCH
                if (_286)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _292 = xe_uniform_bool_loop_constants.bool_constants[0].x & 4u;
                bool _293 = _292 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_293)
                {
                    _83 = 190;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                break;
            }
        }
        break;
    }
}

