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
                    _83 = 1029;
                    _84 = _83;
                    continue;
                }
                uint _100 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _101 = _100 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_101)
                {
                    break;
                }
                uint _107 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _108 = _107 != 0u;
                SPIRV_CROSS_BRANCH
                if (_108)
                {
                    _83 = 5;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _118 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _119 = _118 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_119)
                {
                    break;
                }
                uint _124 = xe_uniform_bool_loop_constants.bool_constants[1].x & 64u;
                bool _125 = _124 != 0u;
                SPIRV_CROSS_BRANCH
                if (_125)
                {
                    _83 = 2308;
                    _84 = _83;
                    continue;
                }
                uint _131 = xe_uniform_bool_loop_constants.bool_constants[0].x & 4u;
                bool _132 = _131 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_132)
                {
                }
                uint _138 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _139 = _138 != 0u;
                SPIRV_CROSS_BRANCH
                if (_139)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _146 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _147 = _146 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_147)
                {
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                uint _152 = xe_uniform_bool_loop_constants.bool_constants[0].z & 4u;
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
                uint _161 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _162 = _161 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_162)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _167 = xe_uniform_bool_loop_constants.bool_constants[0].z & 4u;
                bool _168 = _167 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_168)
                {
                    break;
                }
                uvec4 _171 = xe_var_loop_count;
                uint _173 = _171.x - 1u;
                ivec4 _174 = xe_var_loop_address;
                bool _175 = _173 != 0u;
                bool _177 = _175 && xe_var_predicate;
                if (_177)
                {
                    uvec4 _180 = _171;
                    _180.x = _173;
                    xe_var_loop_count = _180;
                    int _186 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _189 = bitfieldExtract(_186, 16, 8);
                    int _190 = _174.x + _189;
                    ivec4 _191 = _174;
                    _191.x = _190;
                    xe_var_loop_address = _191;
                    _83 = 172;
                    _84 = _83;
                    continue;
                }
                uvec4 _196 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _196;
                ivec4 _200 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _200;
                uvec4 _201 = xe_var_loop_count;
                uint _203 = _201.x - 1u;
                ivec4 _204 = xe_var_loop_address;
                bool _205 = _203 != 0u;
                bool _207 = _205 && xe_var_predicate;
                if (_207)
                {
                    uvec4 _210 = _201;
                    _210.x = _203;
                    xe_var_loop_count = _210;
                    int _214 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _215 = bitfieldExtract(_214, 16, 8);
                    int _216 = _204.x + _215;
                    ivec4 _217 = _204;
                    _217.x = _216;
                    xe_var_loop_address = _217;
                    _83 = 17;
                    _84 = _83;
                    continue;
                }
                uvec4 _222 = uvec4(_201.yzw, 0u);
                xe_var_loop_count = _222;
                ivec4 _226 = ivec4(_204.yzw, 0);
                xe_var_loop_address = _226;
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                break;
            }
            case 5:
            {
                uint _100 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _101 = _100 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_101)
                {
                    break;
                }
                uint _107 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _108 = _107 != 0u;
                SPIRV_CROSS_BRANCH
                if (_108)
                {
                    _83 = 5;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _118 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _119 = _118 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_119)
                {
                    break;
                }
                uint _124 = xe_uniform_bool_loop_constants.bool_constants[1].x & 64u;
                bool _125 = _124 != 0u;
                SPIRV_CROSS_BRANCH
                if (_125)
                {
                    _83 = 2308;
                    _84 = _83;
                    continue;
                }
                uint _131 = xe_uniform_bool_loop_constants.bool_constants[0].x & 4u;
                bool _132 = _131 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_132)
                {
                }
                uint _138 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _139 = _138 != 0u;
                SPIRV_CROSS_BRANCH
                if (_139)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _146 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _147 = _146 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_147)
                {
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                uint _152 = xe_uniform_bool_loop_constants.bool_constants[0].z & 4u;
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
                uint _161 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _162 = _161 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_162)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _167 = xe_uniform_bool_loop_constants.bool_constants[0].z & 4u;
                bool _168 = _167 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_168)
                {
                    break;
                }
                uvec4 _171 = xe_var_loop_count;
                uint _173 = _171.x - 1u;
                ivec4 _174 = xe_var_loop_address;
                bool _175 = _173 != 0u;
                bool _177 = _175 && xe_var_predicate;
                if (_177)
                {
                    uvec4 _180 = _171;
                    _180.x = _173;
                    xe_var_loop_count = _180;
                    int _186 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _189 = bitfieldExtract(_186, 16, 8);
                    int _190 = _174.x + _189;
                    ivec4 _191 = _174;
                    _191.x = _190;
                    xe_var_loop_address = _191;
                    _83 = 172;
                    _84 = _83;
                    continue;
                }
                uvec4 _196 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _196;
                ivec4 _200 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _200;
                uvec4 _201 = xe_var_loop_count;
                uint _203 = _201.x - 1u;
                ivec4 _204 = xe_var_loop_address;
                bool _205 = _203 != 0u;
                bool _207 = _205 && xe_var_predicate;
                if (_207)
                {
                    uvec4 _210 = _201;
                    _210.x = _203;
                    xe_var_loop_count = _210;
                    int _214 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _215 = bitfieldExtract(_214, 16, 8);
                    int _216 = _204.x + _215;
                    ivec4 _217 = _204;
                    _217.x = _216;
                    xe_var_loop_address = _217;
                    _83 = 17;
                    _84 = _83;
                    continue;
                }
                uvec4 _222 = uvec4(_201.yzw, 0u);
                xe_var_loop_count = _222;
                ivec4 _226 = ivec4(_204.yzw, 0);
                xe_var_loop_address = _226;
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                break;
            }
            case 17:
            {
                uint _146 = xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u;
                bool _147 = _146 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_147)
                {
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                uint _152 = xe_uniform_bool_loop_constants.bool_constants[0].z & 4u;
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
                uint _161 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _162 = _161 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_162)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _167 = xe_uniform_bool_loop_constants.bool_constants[0].z & 4u;
                bool _168 = _167 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_168)
                {
                    break;
                }
                uvec4 _171 = xe_var_loop_count;
                uint _173 = _171.x - 1u;
                ivec4 _174 = xe_var_loop_address;
                bool _175 = _173 != 0u;
                bool _177 = _175 && xe_var_predicate;
                if (_177)
                {
                    uvec4 _180 = _171;
                    _180.x = _173;
                    xe_var_loop_count = _180;
                    int _186 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _189 = bitfieldExtract(_186, 16, 8);
                    int _190 = _174.x + _189;
                    ivec4 _191 = _174;
                    _191.x = _190;
                    xe_var_loop_address = _191;
                    _83 = 172;
                    _84 = _83;
                    continue;
                }
                uvec4 _196 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _196;
                ivec4 _200 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _200;
                uvec4 _201 = xe_var_loop_count;
                uint _203 = _201.x - 1u;
                ivec4 _204 = xe_var_loop_address;
                bool _205 = _203 != 0u;
                bool _207 = _205 && xe_var_predicate;
                if (_207)
                {
                    uvec4 _210 = _201;
                    _210.x = _203;
                    xe_var_loop_count = _210;
                    int _214 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _215 = bitfieldExtract(_214, 16, 8);
                    int _216 = _204.x + _215;
                    ivec4 _217 = _204;
                    _217.x = _216;
                    xe_var_loop_address = _217;
                    _83 = 17;
                    _84 = _83;
                    continue;
                }
                uvec4 _222 = uvec4(_201.yzw, 0u);
                xe_var_loop_count = _222;
                ivec4 _226 = ivec4(_204.yzw, 0);
                xe_var_loop_address = _226;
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

