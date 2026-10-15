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
                    _83 = 1285;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 134217728u) != 0u))
                {
                    _83 = 1286;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 2u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 1u) != 0u)
                {
                    _83 = 1029;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 2u) != 0u))
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 1u) != 0u))
                {
                    _83 = 1028;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[0].z & 2u) != 0u))
                {
                    break;
                }
                uvec4 _141 = xe_var_loop_count;
                uint _143 = _141.x - 1u;
                ivec4 _144 = xe_var_loop_address;
                if ((_143 != 0u) && xe_var_predicate)
                {
                    uvec4 _150 = _141;
                    _150.x = _143;
                    xe_var_loop_count = _150;
                    ivec4 _160 = _144;
                    _160.x = _144.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].y), 16, 8);
                    xe_var_loop_address = _160;
                    _83 = 1532;
                    _84 = _83;
                    continue;
                }
                xe_var_loop_count = uvec4(_141.yzw, 0u);
                xe_var_loop_address = ivec4(_144.yzw, 0);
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
                    int _184 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _185 = bitfieldExtract(_184, 16, 8);
                    int _186 = _174.x + _185;
                    ivec4 _187 = _174;
                    _187.x = _186;
                    xe_var_loop_address = _187;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                uvec4 _192 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _192;
                ivec4 _196 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _196;
                uint _199 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _200 = _199 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_200)
                {
                }
                uint _206 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _207 = _206 != 0u;
                SPIRV_CROSS_BRANCH
                if (_207)
                {
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                uvec4 _210 = xe_var_loop_count;
                uint _212 = _210.x - 1u;
                ivec4 _213 = xe_var_loop_address;
                bool _214 = _212 != 0u;
                bool _216 = _214 && xe_var_predicate;
                if (_216)
                {
                    uvec4 _219 = _210;
                    _219.x = _212;
                    xe_var_loop_count = _219;
                    int _223 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _224 = bitfieldExtract(_223, 16, 8);
                    int _225 = _213.x + _224;
                    ivec4 _226 = _213;
                    _226.x = _225;
                    xe_var_loop_address = _226;
                    _83 = 190;
                    _84 = _83;
                    continue;
                }
                uvec4 _231 = uvec4(_210.yzw, 0u);
                xe_var_loop_count = _231;
                ivec4 _235 = ivec4(_213.yzw, 0);
                xe_var_loop_address = _235;
                uint _238 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _239 = _238 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_239)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _247 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _248 = _247 != 0u;
                SPIRV_CROSS_BRANCH
                if (_248)
                {
                    _83 = 1036;
                    _84 = _83;
                    continue;
                }
                uint _255 = xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u;
                bool _256 = _255 != 0u;
                SPIRV_CROSS_BRANCH
                if (_256)
                {
                    break;
                }
                uint _262 = xe_uniform_bool_loop_constants.bool_constants[1].x & 65536u;
                bool _263 = _262 != 0u;
                SPIRV_CROSS_BRANCH
                if (_263)
                {
                    _83 = 2059;
                    _84 = _83;
                    continue;
                }
                uint _269 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _270 = _269 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_270)
                {
                }
                uint _275 = xe_uniform_bool_loop_constants.bool_constants[1].x & 64u;
                bool _276 = _275 != 0u;
                SPIRV_CROSS_BRANCH
                if (_276)
                {
                    _83 = 1025;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uvec4 _283 = xe_var_loop_count;
                uint _285 = _283.x - 1u;
                ivec4 _286 = xe_var_loop_address;
                bool _287 = _285 != 0u;
                bool _289 = _287 && xe_var_predicate;
                if (_289)
                {
                    uvec4 _292 = _283;
                    _292.x = _285;
                    xe_var_loop_count = _292;
                    int _296 = int(xe_uniform_bool_loop_constants.loop_constants[7].x);
                    int _297 = bitfieldExtract(_296, 16, 8);
                    int _298 = _286.x + _297;
                    ivec4 _299 = _286;
                    _299.x = _298;
                    xe_var_loop_address = _299;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                uvec4 _303 = uvec4(_283.yzw, 0u);
                xe_var_loop_count = _303;
                ivec4 _307 = ivec4(_286.yzw, 0);
                xe_var_loop_address = _307;
                uint _310 = xe_uniform_bool_loop_constants.bool_constants[0].z & 64u;
                bool _311 = _310 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_311)
                {
                    _83 = 1033;
                    _84 = _83;
                    continue;
                }
                uint _317 = xe_uniform_bool_loop_constants.bool_constants[1].z & 4u;
                bool _318 = _317 != 0u;
                SPIRV_CROSS_BRANCH
                if (_318)
                {
                    break;
                }
                uint _323 = xe_uniform_bool_loop_constants.bool_constants[1].z & 4u;
                bool _324 = _323 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_324)
                {
                    break;
                }
                uint _330 = xe_uniform_bool_loop_constants.bool_constants[1].x & 33554432u;
                bool _331 = _330 != 0u;
                SPIRV_CROSS_BRANCH
                if (_331)
                {
                    _83 = 2560;
                    _84 = _83;
                    continue;
                }
                uint _337 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _338 = _337 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_338)
                {
                    _83 = 180;
                    _84 = _83;
                    continue;
                }
                break;
            }
            case 27:
            {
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
                    int _184 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _185 = bitfieldExtract(_184, 16, 8);
                    int _186 = _174.x + _185;
                    ivec4 _187 = _174;
                    _187.x = _186;
                    xe_var_loop_address = _187;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                uvec4 _192 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _192;
                ivec4 _196 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _196;
                uint _199 = xe_uniform_bool_loop_constants.bool_constants[0].x & 1u;
                bool _200 = _199 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_200)
                {
                }
                uint _206 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _207 = _206 != 0u;
                SPIRV_CROSS_BRANCH
                if (_207)
                {
                    _83 = 0;
                    _84 = _83;
                    continue;
                }
                uvec4 _210 = xe_var_loop_count;
                uint _212 = _210.x - 1u;
                ivec4 _213 = xe_var_loop_address;
                bool _214 = _212 != 0u;
                bool _216 = _214 && xe_var_predicate;
                if (_216)
                {
                    uvec4 _219 = _210;
                    _219.x = _212;
                    xe_var_loop_count = _219;
                    int _223 = int(xe_uniform_bool_loop_constants.loop_constants[7].z);
                    int _224 = bitfieldExtract(_223, 16, 8);
                    int _225 = _213.x + _224;
                    ivec4 _226 = _213;
                    _226.x = _225;
                    xe_var_loop_address = _226;
                    _83 = 190;
                    _84 = _83;
                    continue;
                }
                uvec4 _231 = uvec4(_210.yzw, 0u);
                xe_var_loop_count = _231;
                ivec4 _235 = ivec4(_213.yzw, 0);
                xe_var_loop_address = _235;
                uint _238 = xe_uniform_bool_loop_constants.bool_constants[0].z & 2u;
                bool _239 = _238 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_239)
                {
                    break;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uint _247 = xe_uniform_bool_loop_constants.bool_constants[1].y & 4096u;
                bool _248 = _247 != 0u;
                SPIRV_CROSS_BRANCH
                if (_248)
                {
                    _83 = 1036;
                    _84 = _83;
                    continue;
                }
                uint _255 = xe_uniform_bool_loop_constants.bool_constants[0].y & 2147483648u;
                bool _256 = _255 != 0u;
                SPIRV_CROSS_BRANCH
                if (_256)
                {
                    break;
                }
                uint _262 = xe_uniform_bool_loop_constants.bool_constants[1].x & 65536u;
                bool _263 = _262 != 0u;
                SPIRV_CROSS_BRANCH
                if (_263)
                {
                    _83 = 2059;
                    _84 = _83;
                    continue;
                }
                uint _269 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _270 = _269 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_270)
                {
                }
                uint _275 = xe_uniform_bool_loop_constants.bool_constants[1].x & 64u;
                bool _276 = _275 != 0u;
                SPIRV_CROSS_BRANCH
                if (_276)
                {
                    _83 = 1025;
                    _84 = _83;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    break;
                }
                uvec4 _283 = xe_var_loop_count;
                uint _285 = _283.x - 1u;
                ivec4 _286 = xe_var_loop_address;
                bool _287 = _285 != 0u;
                bool _289 = _287 && xe_var_predicate;
                if (_289)
                {
                    uvec4 _292 = _283;
                    _292.x = _285;
                    xe_var_loop_count = _292;
                    int _296 = int(xe_uniform_bool_loop_constants.loop_constants[7].x);
                    int _297 = bitfieldExtract(_296, 16, 8);
                    int _298 = _286.x + _297;
                    ivec4 _299 = _286;
                    _299.x = _298;
                    xe_var_loop_address = _299;
                    _83 = 27;
                    _84 = _83;
                    continue;
                }
                uvec4 _303 = uvec4(_283.yzw, 0u);
                xe_var_loop_count = _303;
                ivec4 _307 = ivec4(_286.yzw, 0);
                xe_var_loop_address = _307;
                uint _310 = xe_uniform_bool_loop_constants.bool_constants[0].z & 64u;
                bool _311 = _310 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_311)
                {
                    _83 = 1033;
                    _84 = _83;
                    continue;
                }
                uint _317 = xe_uniform_bool_loop_constants.bool_constants[1].z & 4u;
                bool _318 = _317 != 0u;
                SPIRV_CROSS_BRANCH
                if (_318)
                {
                    break;
                }
                uint _323 = xe_uniform_bool_loop_constants.bool_constants[1].z & 4u;
                bool _324 = _323 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_324)
                {
                    break;
                }
                uint _330 = xe_uniform_bool_loop_constants.bool_constants[1].x & 33554432u;
                bool _331 = _330 != 0u;
                SPIRV_CROSS_BRANCH
                if (_331)
                {
                    _83 = 2560;
                    _84 = _83;
                    continue;
                }
                uint _337 = xe_uniform_bool_loop_constants.bool_constants[0].x & 2u;
                bool _338 = _337 != 0u;
                SPIRV_CROSS_BRANCH
                if (!_338)
                {
                    _83 = 180;
                    _84 = _83;
                    continue;
                }
                break;
            }
        }
        break;
    }
}

