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
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u)
                {
                    _83 = 1028;
                    _84 = _83;
                    continue;
                }
                uint _100 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _101 = _100 != 0u;
                SPIRV_CROSS_BRANCH
                if (_101)
                {
                    _83 = 4;
                    _84 = _83;
                    continue;
                }
                uint _108 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _109 = _108 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_109)
                {
                    break;
                }
                uint _114 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _115 = _114 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_115)
                {
                    break;
                }
                uint _120 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _121 = _120 != 0u;
                SPIRV_CROSS_BRANCH
                if (_121)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _127 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _128 = _127 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_128)
                {
                }
                uint _134 = xe_uniform_bool_loop_constants.bool_constants[1].x & 64u;
                bool _135 = _134 != 0u;
                SPIRV_CROSS_BRANCH
                if (_135)
                {
                    _83 = 260;
                    _84 = _83;
                    continue;
                }
                uint _141 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _142 = _141 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_142)
                {
                }
                uint _147 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _148 = _147 != 0u;
                SPIRV_CROSS_BRANCH
                if (_148)
                {
                    _83 = 1028;
                    _84 = _83;
                    continue;
                }
                uint _153 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _154 = _153 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_154)
                {
                }
                uvec4 _157 = xe_var_loop_count;
                uint _159 = _157.x - 1u;
                ivec4 _160 = xe_var_loop_address;
                bool _161 = _159 != 0u;
                bool _163 = _161 && xe_var_predicate;
                if (_163)
                {
                    uvec4 _166 = _157;
                    _166.x = _159;
                    xe_var_loop_count = _166;
                    int _172 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _175 = bitfieldExtract(_172, 16, 8);
                    int _176 = _160.x + _175;
                    ivec4 _177 = _160;
                    _177.x = _176;
                    xe_var_loop_address = _177;
                    _83 = 1132;
                    _84 = _83;
                    continue;
                }
                uvec4 _182 = uvec4(_157.yzw, 0u);
                xe_var_loop_count = _182;
                ivec4 _186 = ivec4(_160.yzw, 0);
                xe_var_loop_address = _186;
                uint _189 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _190 = _189 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_190)
                {
                    break;
                }
                uint _195 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _196 = _195 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_196)
                {
                    _83 = 1028;
                    _84 = _83;
                    continue;
                }
                uint _201 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _202 = _201 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_202)
                {
                    break;
                }
                uint _207 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _208 = _207 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_208)
                {
                    break;
                }
                uint _213 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _214 = _213 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_214)
                {
                    break;
                }
                uint _219 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _220 = _219 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_220)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _228 = xe_uniform_bool_loop_constants.bool_constants[1].z & 1u;
                bool _229 = _228 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_229)
                {
                    break;
                }
                uint _234 = xe_uniform_bool_loop_constants.bool_constants[1].x & 2u;
                bool _235 = _234 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_235)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _244 = xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u;
                bool _245 = _244 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_245)
                {
                    _83 = 1025;
                    _84 = _83;
                    continue;
                }
                uvec4 _249 = xe_var_loop_count;
                uint _251 = _249.x - 1u;
                ivec4 _252 = xe_var_loop_address;
                bool _253 = _251 != 0u;
                bool _255 = _253 && xe_var_predicate;
                if (_255)
                {
                    uvec4 _258 = _249;
                    _258.x = _251;
                    xe_var_loop_count = _258;
                    int _262 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _263 = bitfieldExtract(_262, 16, 8);
                    int _264 = _252.x + _263;
                    ivec4 _265 = _252;
                    _265.x = _264;
                    xe_var_loop_address = _265;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                uvec4 _270 = uvec4(_249.yzw, 0u);
                xe_var_loop_count = _270;
                ivec4 _274 = ivec4(_252.yzw, 0);
                xe_var_loop_address = _274;
                uvec4 _275 = xe_var_loop_count;
                uint _277 = _275.x - 1u;
                ivec4 _278 = xe_var_loop_address;
                bool _279 = _277 != 0u;
                if (_279)
                {
                    uvec4 _282 = _275;
                    _282.x = _277;
                    xe_var_loop_count = _282;
                    int _286 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _287 = bitfieldExtract(_286, 16, 8);
                    int _288 = _278.x + _287;
                    ivec4 _289 = _278;
                    _289.x = _288;
                    xe_var_loop_address = _289;
                    _83 = 108;
                    _84 = _83;
                    continue;
                }
                uvec4 _294 = uvec4(_275.yzw, 0u);
                xe_var_loop_count = _294;
                ivec4 _298 = ivec4(_278.yzw, 0);
                xe_var_loop_address = _298;
                break;
            }
            case 4:
            {
                uint _100 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _101 = _100 != 0u;
                SPIRV_CROSS_BRANCH
                if (_101)
                {
                    _83 = 4;
                    _84 = _83;
                    continue;
                }
                uint _108 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _109 = _108 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_109)
                {
                    break;
                }
                uint _114 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _115 = _114 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_115)
                {
                    break;
                }
                uint _120 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _121 = _120 != 0u;
                SPIRV_CROSS_BRANCH
                if (_121)
                {
                    _83 = 1024;
                    _84 = _83;
                    continue;
                }
                uint _127 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _128 = _127 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_128)
                {
                }
                uint _134 = xe_uniform_bool_loop_constants.bool_constants[1].x & 64u;
                bool _135 = _134 != 0u;
                SPIRV_CROSS_BRANCH
                if (_135)
                {
                    _83 = 260;
                    _84 = _83;
                    continue;
                }
                uint _141 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _142 = _141 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_142)
                {
                }
                uint _147 = xe_uniform_bool_loop_constants.bool_constants[1].x & 134217728u;
                bool _148 = _147 != 0u;
                SPIRV_CROSS_BRANCH
                if (_148)
                {
                    _83 = 1028;
                    _84 = _83;
                    continue;
                }
                uint _153 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _154 = _153 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_154)
                {
                }
                uvec4 _157 = xe_var_loop_count;
                uint _159 = _157.x - 1u;
                ivec4 _160 = xe_var_loop_address;
                bool _161 = _159 != 0u;
                bool _163 = _161 && xe_var_predicate;
                if (_163)
                {
                    uvec4 _166 = _157;
                    _166.x = _159;
                    xe_var_loop_count = _166;
                    int _172 = int(xe_uniform_bool_loop_constants.loop_constants[7].w);
                    int _175 = bitfieldExtract(_172, 16, 8);
                    int _176 = _160.x + _175;
                    ivec4 _177 = _160;
                    _177.x = _176;
                    xe_var_loop_address = _177;
                    _83 = 1132;
                    _84 = _83;
                    continue;
                }
                uvec4 _182 = uvec4(_157.yzw, 0u);
                xe_var_loop_count = _182;
                ivec4 _186 = ivec4(_160.yzw, 0);
                xe_var_loop_address = _186;
                uint _189 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _190 = _189 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_190)
                {
                    break;
                }
                uint _195 = xe_uniform_bool_loop_constants.bool_constants[1].x & 1u;
                bool _196 = _195 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_196)
                {
                    _83 = 1028;
                    _84 = _83;
                    continue;
                }
                uint _201 = xe_uniform_bool_loop_constants.bool_constants[0].z & 1u;
                bool _202 = _201 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_202)
                {
                    break;
                }
                uint _207 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _208 = _207 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_208)
                {
                    break;
                }
                uint _213 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _214 = _213 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_214)
                {
                    break;
                }
                uint _219 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _220 = _219 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_220)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _228 = xe_uniform_bool_loop_constants.bool_constants[1].z & 1u;
                bool _229 = _228 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_229)
                {
                    break;
                }
                uint _234 = xe_uniform_bool_loop_constants.bool_constants[1].x & 2u;
                bool _235 = _234 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_235)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    break;
                }
                uint _244 = xe_uniform_bool_loop_constants.bool_constants[0].w & 131072u;
                bool _245 = _244 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_245)
                {
                    _83 = 1025;
                    _84 = _83;
                    continue;
                }
                uvec4 _249 = xe_var_loop_count;
                uint _251 = _249.x - 1u;
                ivec4 _252 = xe_var_loop_address;
                bool _253 = _251 != 0u;
                bool _255 = _253 && xe_var_predicate;
                if (_255)
                {
                    uvec4 _258 = _249;
                    _258.x = _251;
                    xe_var_loop_count = _258;
                    int _262 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _263 = bitfieldExtract(_262, 16, 8);
                    int _264 = _252.x + _263;
                    ivec4 _265 = _252;
                    _265.x = _264;
                    xe_var_loop_address = _265;
                    _83 = 198;
                    _84 = _83;
                    continue;
                }
                uvec4 _270 = uvec4(_249.yzw, 0u);
                xe_var_loop_count = _270;
                ivec4 _274 = ivec4(_252.yzw, 0);
                xe_var_loop_address = _274;
                uvec4 _275 = xe_var_loop_count;
                uint _277 = _275.x - 1u;
                ivec4 _278 = xe_var_loop_address;
                bool _279 = _277 != 0u;
                if (_279)
                {
                    uvec4 _282 = _275;
                    _282.x = _277;
                    xe_var_loop_count = _282;
                    int _286 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _287 = bitfieldExtract(_286, 16, 8);
                    int _288 = _278.x + _287;
                    ivec4 _289 = _278;
                    _289.x = _288;
                    xe_var_loop_address = _289;
                    _83 = 108;
                    _84 = _83;
                    continue;
                }
                uvec4 _294 = uvec4(_275.yzw, 0u);
                xe_var_loop_count = _294;
                ivec4 _298 = ivec4(_278.yzw, 0);
                xe_var_loop_address = _298;
                break;
            }
        }
        break;
    }
}

