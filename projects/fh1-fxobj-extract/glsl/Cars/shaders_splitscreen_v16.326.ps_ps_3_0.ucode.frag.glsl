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
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u) != 0u))
                {
                    _83 = 0;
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
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].y & 2u) != 0u)
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u) != 0u)
                {
                    _83 = 1287;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u) != 0u)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _145 = xe_uniform_bool_loop_constants.bool_constants[0].w & 4096u;
                bool _146 = _145 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_146)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _152 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _153 = _152 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_153)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _161 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _162 = _161 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_162)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _170 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _171 = _170 != 0u;
                SPIRV_CROSS_BRANCH
                if (_171)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _179 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _180 = _179 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_180)
                {
                    break;
                }
                uint _186 = xe_uniform_bool_loop_constants.bool_constants[1].y & 262144u;
                bool _187 = _186 != 0u;
                SPIRV_CROSS_BRANCH
                if (_187)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _192 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _193 = _192 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_193)
                {
                    _83 = 180;
                    _84 = _83;
                    continue;
                }
                uvec4 _200 = xe_var_loop_count;
                uint _201 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].w, 0, 8);
                uvec4 _205 = uvec4(_201, _200.xyz);
                xe_var_loop_count = _205;
                ivec4 _206 = xe_var_loop_address;
                uint _207 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].w, 8, 8);
                int _208 = int(_207);
                ivec4 _212 = ivec4(_208, _206.xyz);
                xe_var_loop_address = _212;
                bool _213 = _201 == 0u;
                if (_213)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                uvec4 _216 = xe_var_loop_count;
                uint _218 = _216.x - 1u;
                ivec4 _219 = xe_var_loop_address;
                bool _220 = _218 != 0u;
                if (_220)
                {
                    uvec4 _223 = _216;
                    _223.x = _218;
                    xe_var_loop_count = _223;
                    int _228 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _230 = bitfieldExtract(_228, 16, 8);
                    int _231 = _219.x + _230;
                    ivec4 _232 = _219;
                    _232.x = _231;
                    xe_var_loop_address = _232;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                uvec4 _237 = uvec4(_216.yzw, 0u);
                xe_var_loop_count = _237;
                ivec4 _241 = ivec4(_219.yzw, 0);
                xe_var_loop_address = _241;
                uint _244 = xe_uniform_bool_loop_constants.bool_constants[1].z & 1u;
                bool _245 = _244 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_245)
                {
                    break;
                }
                break;
            }
            case 27:
            {
                uint _145 = xe_uniform_bool_loop_constants.bool_constants[0].w & 4096u;
                bool _146 = _145 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_146)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _152 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _153 = _152 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_153)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _161 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _162 = _161 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_162)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _170 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _171 = _170 != 0u;
                SPIRV_CROSS_BRANCH
                if (_171)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _179 = xe_uniform_bool_loop_constants.bool_constants[1].z & 2u;
                bool _180 = _179 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_180)
                {
                    break;
                }
                uint _186 = xe_uniform_bool_loop_constants.bool_constants[1].y & 262144u;
                bool _187 = _186 != 0u;
                SPIRV_CROSS_BRANCH
                if (_187)
                {
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                uint _192 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _193 = _192 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_193)
                {
                    _83 = 180;
                    _84 = _83;
                    continue;
                }
                uvec4 _200 = xe_var_loop_count;
                uint _201 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].w, 0, 8);
                uvec4 _205 = uvec4(_201, _200.xyz);
                xe_var_loop_count = _205;
                ivec4 _206 = xe_var_loop_address;
                uint _207 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[3].w, 8, 8);
                int _208 = int(_207);
                ivec4 _212 = ivec4(_208, _206.xyz);
                xe_var_loop_address = _212;
                bool _213 = _201 == 0u;
                if (_213)
                {
                    _83 = 1280;
                    _84 = _83;
                    continue;
                }
                uvec4 _216 = xe_var_loop_count;
                uint _218 = _216.x - 1u;
                ivec4 _219 = xe_var_loop_address;
                bool _220 = _218 != 0u;
                if (_220)
                {
                    uvec4 _223 = _216;
                    _223.x = _218;
                    xe_var_loop_count = _223;
                    int _228 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _230 = bitfieldExtract(_228, 16, 8);
                    int _231 = _219.x + _230;
                    ivec4 _232 = _219;
                    _232.x = _231;
                    xe_var_loop_address = _232;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                uvec4 _237 = uvec4(_216.yzw, 0u);
                xe_var_loop_count = _237;
                ivec4 _241 = ivec4(_219.yzw, 0);
                xe_var_loop_address = _241;
                uint _244 = xe_uniform_bool_loop_constants.bool_constants[1].z & 1u;
                bool _245 = _244 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_245)
                {
                    break;
                }
                break;
            }
        }
        break;
    }
}

