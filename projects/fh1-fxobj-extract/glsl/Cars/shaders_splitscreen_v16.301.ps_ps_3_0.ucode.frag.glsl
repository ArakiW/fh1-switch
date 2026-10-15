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
#extension GL_OES_sample_variables : require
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

layout(binding = 2, std140) uniform XeFloatConstants {
    highp vec4 float_constants[256];
} xe_uniform_float_constants;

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

layout(location = 0) invariant out highp vec4 xe_out_fragment_data_0;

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
    xe_out_fragment_data_0 = vec4(0.0);
    SPIRV_CROSS_LOOP
    for (;;)
    {
        highp float _103 = xe_uniform_float_constants.float_constants[0].z + xe_uniform_float_constants.float_constants[0].x;
        highp float _109 = floor(xe_uniform_float_constants.float_constants[113].y);
        highp float _304 = isnan(-256.0) ? _109 : (isnan(_109) ? (-256.0) : max(_109, -256.0));
        xe_var_address_register = int(isnan(255.0) ? _304 : (isnan(_304) ? 255.0 : min(_304, 255.0)));
        highp float _115 = (xe_uniform_float_constants.float_constants[113].y >= xe_uniform_float_constants.float_constants[113].x) ? xe_uniform_float_constants.float_constants[113].y : xe_uniform_float_constants.float_constants[113].x;
        xe_var_previous_scalar = _115;
        highp float _315 = isnan(0.0) ? _103 : (isnan(_103) ? 0.0 : max(_103, 0.0));
        highp vec4 _118 = vec4(xe_out_fragment_data_0.x, xe_out_fragment_data_0.y, xe_out_fragment_data_0.z, vec2(0.0, 1.0).y);
        _118.z = isnan(1.0) ? _315 : (isnan(_315) ? 1.0 : min(_315, 1.0));
        xe_out_fragment_data_0 = _118;
        highp float _326 = isnan(0.0) ? _115 : (isnan(_115) ? 0.0 : max(_115, 0.0));
        highp vec4 _121 = xe_out_fragment_data_0;
        _121.y = isnan(1.0) ? _326 : (isnan(_326) ? 1.0 : min(_326, 1.0));
        xe_out_fragment_data_0 = _121;
        if (!xe_var_predicate)
        {
            int _129 = xe_var_loop_address.x + 136;
            xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_129].y) + (-xe_uniform_float_constants.float_constants[_129].x);
        }
        break;
    }
    gl_SampleMask[0] = int(4294967295u);
    uint _144 = bitfieldExtract(xe_uniform_system_constants.flags, int(16u), int(3u));
    SPIRV_CROSS_BRANCH
    if (_144 != 7u)
    {
        bool _177;
        SPIRV_CROSS_BRANCH
        if (_144 == 5u)
        {
            _177 = xe_out_fragment_data_0.w != xe_uniform_system_constants.alpha_test_reference;
        }
        else
        {
            _177 = (((xe_out_fragment_data_0.w < xe_uniform_system_constants.alpha_test_reference) && ((_144 & 1u) != 0u)) || ((xe_out_fragment_data_0.w == xe_uniform_system_constants.alpha_test_reference) && ((_144 & 2u) != 0u))) || ((xe_out_fragment_data_0.w > xe_uniform_system_constants.alpha_test_reference) && ((_144 & 4u) != 0u));
        }
        SPIRV_CROSS_BRANCH
        if (!_177)
        {
            discard;
        }
    }
    SPIRV_CROSS_BRANCH
    if (xe_uniform_system_constants.alpha_to_mask != 0u)
    {
        highp float _203 = float(bitfieldExtract(xe_uniform_system_constants.alpha_to_mask, int(((uint(gl_FragCoord.x) & 1u) | ((uint(gl_FragCoord.y) & 1u) << 1u)) << 1u), int(2u)));
        uint _250;
        SPIRV_CROSS_BRANCH
        switch (bitfieldExtract(xe_uniform_system_constants.flags, int(13u), int(2u)))
        {
            case 1u:
            {
                uint _222 = (xe_out_fragment_data_0.w >= (0.5 - (_203 * 0.125))) ? (0u | 1u) : 0u;
                _250 = (xe_out_fragment_data_0.w >= (1.0 - (_203 * 0.125))) ? (_222 | 8u) : _222;
                break;
            }
            case 2u:
            {
                uint _234 = (xe_out_fragment_data_0.w >= (0.75 - (_203 * 0.0625))) ? (0u | 1u) : 0u;
                uint _239 = (xe_out_fragment_data_0.w >= (0.25 - (_203 * 0.0625))) ? (_234 | 4u) : _234;
                uint _244 = (xe_out_fragment_data_0.w >= (0.5 - (_203 * 0.0625))) ? (_239 | 2u) : _239;
                _250 = (xe_out_fragment_data_0.w >= (1.0 - (_203 * 0.0625))) ? (_244 | 8u) : _244;
                break;
            }
            default:
            {
                _250 = (xe_out_fragment_data_0.w >= (1.0 - (_203 * 0.25))) ? (0u | 1u) : 0u;
                break;
            }
        }
        SPIRV_CROSS_BRANCH
        if (_250 == 0u)
        {
            discard;
        }
        gl_SampleMask[0] = int(_250);
    }
    highp vec4 _260 = xe_out_fragment_data_0 * xe_uniform_system_constants.color_exp_bias.x;
    highp vec3 _261 = _260.xyz;
    highp vec3 _302;
    SPIRV_CROSS_BRANCH
    if ((xe_uniform_system_constants.flags & 524288u) != 0u)
    {
        highp vec3 _337 = mix(mix(max(_261, vec3(0.0)), vec3(0.0), isnan(_261)), _261, isnan(vec3(0.0)));
        highp vec3 _267 = mix(mix(min(_337, vec3(1.0)), vec3(1.0), isnan(_337)), _337, isnan(vec3(1.0)));
        bvec3 _270 = greaterThanEqual(_267, vec3(0.500488758087158203125));
        bvec3 _283 = greaterThanEqual(_267, vec3(0.062561094760894775390625));
        bvec3 _294 = greaterThanEqual(_267, vec3(0.12512218952178955078125));
        _302 = (trunc(_267 * mix(mix(vec3(1023.0), vec3(511.5), _283), mix(vec3(255.75), vec3(127.875), _270), _294)) * 0.0039215688593685626983642578125) + mix(mix(vec3(0.0), vec3(0.12549020349979400634765625), _283), mix(vec3(0.2509804069995880126953125), vec3(0.501960813999176025390625), _270), _294);
    }
    else
    {
        _302 = _261;
    }
    highp vec4 _303 = vec4(_302.x, _302.y, _302.z, _260.w);
    xe_out_fragment_data_0 = _303;
}

