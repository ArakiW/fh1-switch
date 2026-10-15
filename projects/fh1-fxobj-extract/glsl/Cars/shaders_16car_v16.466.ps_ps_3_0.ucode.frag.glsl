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
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 131072u) != 0u)
                {
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].x & 2u) != 0u))
                {
                }
                uvec4 _119 = xe_var_loop_count;
                uint _121 = _119.x - 1u;
                ivec4 _122 = xe_var_loop_address;
                if ((_121 != 0u) && xe_var_predicate)
                {
                    uvec4 _128 = _119;
                    _128.x = _121;
                    xe_var_loop_count = _128;
                    ivec4 _138 = _122;
                    _138.x = _122.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].z), 16, 8);
                    xe_var_loop_address = _138;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_119.yzw, 0u);
                xe_var_loop_address = ivec4(_122.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uvec4 _151 = xe_var_loop_count;
                uint _153 = _151.x - 1u;
                ivec4 _154 = xe_var_loop_address;
                if (_153 != 0u)
                {
                    uvec4 _158 = _151;
                    _158.x = _153;
                    xe_var_loop_count = _158;
                    ivec4 _165 = _154;
                    _165.x = _154.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].z), 16, 8);
                    xe_var_loop_address = _165;
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_151.yzw, 0u);
                xe_var_loop_address = ivec4(_154.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].x & 1u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _190 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _191 = _190 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_191)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _199 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _200 = _199 != 0u;
                SPIRV_CROSS_BRANCH
                if (_200)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uvec4 _206 = xe_var_loop_count;
                uint _208 = _206.x - 1u;
                ivec4 _209 = xe_var_loop_address;
                bool _210 = _208 != 0u;
                bool _212 = _210 && xe_var_predicate;
                if (_212)
                {
                    uvec4 _215 = _206;
                    _215.x = _208;
                    xe_var_loop_count = _215;
                    int _219 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _220 = bitfieldExtract(_219, 16, 8);
                    int _221 = _209.x + _220;
                    ivec4 _222 = _209;
                    _222.x = _221;
                    xe_var_loop_address = _222;
                    _83 = 1051;
                    _84 = _83;
                    continue;
                }
                uvec4 _227 = uvec4(_206.yzw, 0u);
                xe_var_loop_count = _227;
                ivec4 _231 = ivec4(_209.yzw, 0);
                xe_var_loop_address = _231;
                uint _234 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _235 = _234 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_235)
                {
                }
                uvec4 _238 = xe_var_loop_count;
                uint _240 = _238.x - 1u;
                ivec4 _241 = xe_var_loop_address;
                bool _242 = _240 != 0u;
                bool _244 = _242 && xe_var_predicate;
                if (_244)
                {
                    uvec4 _247 = _238;
                    _247.x = _240;
                    xe_var_loop_count = _247;
                    int _251 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _252 = bitfieldExtract(_251, 16, 8);
                    int _253 = _241.x + _252;
                    ivec4 _254 = _241;
                    _254.x = _253;
                    xe_var_loop_address = _254;
                    _83 = 753;
                    _84 = _83;
                    continue;
                }
                uvec4 _259 = uvec4(_238.yzw, 0u);
                xe_var_loop_count = _259;
                ivec4 _263 = ivec4(_241.yzw, 0);
                xe_var_loop_address = _263;
                uint _267 = xe_uniform_bool_loop_constants.bool_constants[0].y & 4096u;
                bool _268 = _267 != 0u;
                SPIRV_CROSS_BRANCH
                if (_268)
                {
                    _83 = 1030;
                    _84 = _83;
                    continue;
                }
                uint _274 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _275 = _274 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_275)
                {
                    break;
                }
                uint _281 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _282 = _281 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_282)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _288 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _289 = _288 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_289)
                {
                    break;
                }
                break;
            }
            case 27:
            {
                uint _190 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _191 = _190 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_191)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _199 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _200 = _199 != 0u;
                SPIRV_CROSS_BRANCH
                if (_200)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uvec4 _206 = xe_var_loop_count;
                uint _208 = _206.x - 1u;
                ivec4 _209 = xe_var_loop_address;
                bool _210 = _208 != 0u;
                bool _212 = _210 && xe_var_predicate;
                if (_212)
                {
                    uvec4 _215 = _206;
                    _215.x = _208;
                    xe_var_loop_count = _215;
                    int _219 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _220 = bitfieldExtract(_219, 16, 8);
                    int _221 = _209.x + _220;
                    ivec4 _222 = _209;
                    _222.x = _221;
                    xe_var_loop_address = _222;
                    _83 = 1051;
                    _84 = _83;
                    continue;
                }
                uvec4 _227 = uvec4(_206.yzw, 0u);
                xe_var_loop_count = _227;
                ivec4 _231 = ivec4(_209.yzw, 0);
                xe_var_loop_address = _231;
                uint _234 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _235 = _234 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_235)
                {
                }
                uvec4 _238 = xe_var_loop_count;
                uint _240 = _238.x - 1u;
                ivec4 _241 = xe_var_loop_address;
                bool _242 = _240 != 0u;
                bool _244 = _242 && xe_var_predicate;
                if (_244)
                {
                    uvec4 _247 = _238;
                    _247.x = _240;
                    xe_var_loop_count = _247;
                    int _251 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _252 = bitfieldExtract(_251, 16, 8);
                    int _253 = _241.x + _252;
                    ivec4 _254 = _241;
                    _254.x = _253;
                    xe_var_loop_address = _254;
                    _83 = 753;
                    _84 = _83;
                    continue;
                }
                uvec4 _259 = uvec4(_238.yzw, 0u);
                xe_var_loop_count = _259;
                ivec4 _263 = ivec4(_241.yzw, 0);
                xe_var_loop_address = _263;
                uint _267 = xe_uniform_bool_loop_constants.bool_constants[0].y & 4096u;
                bool _268 = _267 != 0u;
                SPIRV_CROSS_BRANCH
                if (_268)
                {
                    _83 = 1030;
                    _84 = _83;
                    continue;
                }
                uint _274 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _275 = _274 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_275)
                {
                    break;
                }
                uint _281 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _282 = _281 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_282)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _288 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _289 = _288 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_289)
                {
                    break;
                }
                break;
            }
        }
        break;
    }
}

