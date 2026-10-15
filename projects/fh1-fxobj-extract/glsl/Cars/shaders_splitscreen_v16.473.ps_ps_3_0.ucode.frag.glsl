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
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                uint _101 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _102 = _101 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_102)
                {
                    break;
                }
                uvec4 _110 = xe_var_loop_count;
                uint _111 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].z, 0, 8);
                uvec4 _115 = uvec4(_111, _110.xyz);
                xe_var_loop_count = _115;
                ivec4 _116 = xe_var_loop_address;
                uint _117 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].z, 8, 8);
                int _118 = int(_117);
                ivec4 _122 = ivec4(_118, _116.xyz);
                xe_var_loop_address = _122;
                bool _123 = _111 == 0u;
                if (_123)
                {
                    _83 = 3;
                    _84 = _83;
                    continue;
                }
                uvec4 _126 = xe_var_loop_count;
                uint _128 = _126.x - 1u;
                ivec4 _129 = xe_var_loop_address;
                bool _130 = _128 != 0u;
                bool _132 = _130 && xe_var_predicate;
                if (_132)
                {
                    uvec4 _135 = _126;
                    _135.x = _128;
                    xe_var_loop_count = _135;
                    int _140 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _142 = bitfieldExtract(_140, 16, 8);
                    int _143 = _129.x + _142;
                    ivec4 _144 = _129;
                    _144.x = _143;
                    xe_var_loop_address = _144;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                uvec4 _149 = uvec4(_126.yzw, 0u);
                xe_var_loop_count = _149;
                ivec4 _153 = ivec4(_129.yzw, 0);
                xe_var_loop_address = _153;
                uint _156 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _157 = _156 != 0u;
                SPIRV_CROSS_BRANCH
                if (_157)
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
                break;
            }
            case 3:
            {
                uint _101 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _102 = _101 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_102)
                {
                    break;
                }
                uvec4 _110 = xe_var_loop_count;
                uint _111 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].z, 0, 8);
                uvec4 _115 = uvec4(_111, _110.xyz);
                xe_var_loop_count = _115;
                ivec4 _116 = xe_var_loop_address;
                uint _117 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].z, 8, 8);
                int _118 = int(_117);
                ivec4 _122 = ivec4(_118, _116.xyz);
                xe_var_loop_address = _122;
                bool _123 = _111 == 0u;
                if (_123)
                {
                    _83 = 3;
                    _84 = _83;
                    continue;
                }
                uvec4 _126 = xe_var_loop_count;
                uint _128 = _126.x - 1u;
                ivec4 _129 = xe_var_loop_address;
                bool _130 = _128 != 0u;
                bool _132 = _130 && xe_var_predicate;
                if (_132)
                {
                    uvec4 _135 = _126;
                    _135.x = _128;
                    xe_var_loop_count = _135;
                    int _140 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _142 = bitfieldExtract(_140, 16, 8);
                    int _143 = _129.x + _142;
                    ivec4 _144 = _129;
                    _144.x = _143;
                    xe_var_loop_address = _144;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                uvec4 _149 = uvec4(_126.yzw, 0u);
                xe_var_loop_count = _149;
                ivec4 _153 = ivec4(_129.yzw, 0);
                xe_var_loop_address = _153;
                uint _156 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _157 = _156 != 0u;
                SPIRV_CROSS_BRANCH
                if (_157)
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
                break;
            }
            case 6:
            {
                uvec4 _110 = xe_var_loop_count;
                uint _111 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].z, 0, 8);
                uvec4 _115 = uvec4(_111, _110.xyz);
                xe_var_loop_count = _115;
                ivec4 _116 = xe_var_loop_address;
                uint _117 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].z, 8, 8);
                int _118 = int(_117);
                ivec4 _122 = ivec4(_118, _116.xyz);
                xe_var_loop_address = _122;
                bool _123 = _111 == 0u;
                if (_123)
                {
                    _83 = 3;
                    _84 = _83;
                    continue;
                }
                uvec4 _126 = xe_var_loop_count;
                uint _128 = _126.x - 1u;
                ivec4 _129 = xe_var_loop_address;
                bool _130 = _128 != 0u;
                bool _132 = _130 && xe_var_predicate;
                if (_132)
                {
                    uvec4 _135 = _126;
                    _135.x = _128;
                    xe_var_loop_count = _135;
                    int _140 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _142 = bitfieldExtract(_140, 16, 8);
                    int _143 = _129.x + _142;
                    ivec4 _144 = _129;
                    _144.x = _143;
                    xe_var_loop_address = _144;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                uvec4 _149 = uvec4(_126.yzw, 0u);
                xe_var_loop_count = _149;
                ivec4 _153 = ivec4(_129.yzw, 0);
                xe_var_loop_address = _153;
                uint _156 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _157 = _156 != 0u;
                SPIRV_CROSS_BRANCH
                if (_157)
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
                break;
            }
        }
        break;
    }
}

