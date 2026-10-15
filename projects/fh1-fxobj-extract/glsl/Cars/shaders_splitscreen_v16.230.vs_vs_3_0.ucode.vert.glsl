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
layout(binding = 0, std140) uniform XeSystemConstants {
uint flags;
uint vertex_index_load_address;
uint vertex_index_endian;
uint line_loop_closing_index;
int vertex_base_index;
uint vertex_index_reset;
uint compute_memexport_vertex_count;
vec4 user_clip_planes[6];
uint vertex_index_min;
uint vertex_index_max;
vec3 ndc_scale;
float point_vertex_diameter_min;
vec3 ndc_offset;
float point_vertex_diameter_max;
vec2 point_constant_diameter;
vec2 point_screen_diameter_to_ndc_radius;
uint textures_resolution_scaled;
uvec4 texture_swizzled_signs[2];
uvec4 texture_swizzles[4];
float alpha_test_reference;
uint alpha_to_mask;
uint edram_32bpp_tile_pitch_dwords_scaled;
uint edram_depth_base_dwords_scaled;
vec4 color_exp_bias;
float edram_poly_offset_front_scale;
float edram_poly_offset_back_scale;
float edram_poly_offset_front_offset;
float edram_poly_offset_back_offset;
uvec2 edram_stencil_front;
uvec2 edram_stencil_back;
uvec4 edram_rt_base_dwords_scaled;
uvec4 edram_rt_format_flags;
uvec4 edram_rt_blend_factors_ops;
uvec4 edram_rt_keep_mask[2];
vec4 edram_rt_clamp[4];
vec4 edram_blend_constant;
} xe_uniform_system_constants;

layout(binding = 1, std140) uniform XeFloatConstants {
    vec4 float_constants[2];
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

void main()
{
    bool xe_var_predicate = false;
    uvec4 xe_var_loop_count = uvec4(0u);
    int xe_var_address_register = 0;
    ivec4 xe_var_loop_address = ivec4(0);
    float xe_var_previous_scalar = 0.0;
    int xe_var_vfetch_address = 0;
    float xe_var_tfetch_lod = 0.0;
    vec3 xe_var_tfetch_gradients_h = vec3(0.0);
    vec3 xe_var_tfetch_gradients_v = vec3(0.0);
    int _92;
    int _93 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_93)
        {
            case 0:
            {
                uint _101 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_101, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_101 == 0u)
                {
                    _92 = 203;
                    _93 = _92;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    int _127 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_127].y)) + (-abs(xe_uniform_float_constants.float_constants[_127].x));
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                }
                uint _151 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_151, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_151 == 0u)
                {
                    _92 = 3211;
                    _93 = _92;
                    continue;
                }
                uvec4 _165 = xe_var_loop_count;
                uint _168 = _165.x - 1u;
                ivec4 _169 = xe_var_loop_address;
                if (_168 != 0u)
                {
                    uvec4 _173 = _165;
                    _173.x = _168;
                    xe_var_loop_count = _173;
                    ivec4 _181 = _169;
                    _181.x = _169.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _181;
                    _92 = 7087;
                    _93 = _92;
                    continue;
                }
                xe_var_loop_count = uvec4(_165.yzw, 0u);
                xe_var_loop_address = ivec4(_169.yzw, 0);
                uvec4 _191 = xe_var_loop_count;
                uint _193 = _191.x - 1u;
                ivec4 _194 = xe_var_loop_address;
                if (_193 != 0u)
                {
                    uvec4 _198 = _191;
                    _198.x = _193;
                    xe_var_loop_count = _198;
                    ivec4 _205 = _194;
                    _205.x = _194.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _205;
                    _92 = 3298;
                    _93 = _92;
                    continue;
                }
                xe_var_loop_count = uvec4(_191.yzw, 0u);
                xe_var_loop_address = ivec4(_194.yzw, 0);
                uint _218 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_218, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_218 == 0u)
                {
                    _92 = 1163;
                    _93 = _92;
                    continue;
                }
                uvec4 _234 = xe_var_loop_count;
                uint _236 = _234.x - 1u;
                ivec4 _237 = xe_var_loop_address;
                if (_236 != 0u)
                {
                    uvec4 _241 = _234;
                    _241.x = _236;
                    xe_var_loop_count = _241;
                    ivec4 _248 = _237;
                    _248.x = _237.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _248;
                    _92 = 4592;
                    _93 = _92;
                    continue;
                }
                xe_var_loop_count = uvec4(_234.yzw, 0u);
                xe_var_loop_address = ivec4(_237.yzw, 0);
                uvec4 _258 = xe_var_loop_count;
                uint _260 = _258.x - 1u;
                ivec4 _261 = xe_var_loop_address;
                if (_260 != 0u)
                {
                    uvec4 _265 = _258;
                    _265.x = _260;
                    xe_var_loop_count = _265;
                    ivec4 _272 = _261;
                    _272.x = _261.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _272;
                    _92 = 3247;
                    _93 = _92;
                    continue;
                }
                xe_var_loop_count = uvec4(_258.yzw, 0u);
                xe_var_loop_address = ivec4(_261.yzw, 0);
                uvec4 _282 = xe_var_loop_count;
                uint _284 = _282.x - 1u;
                ivec4 _285 = xe_var_loop_address;
                if (_284 != 0u)
                {
                    uvec4 _289 = _282;
                    _289.x = _284;
                    xe_var_loop_count = _289;
                    ivec4 _296 = _285;
                    _296.x = _285.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _296;
                    _92 = 3312;
                    _93 = _92;
                    continue;
                }
                xe_var_loop_count = uvec4(_282.yzw, 0u);
                xe_var_loop_address = ivec4(_285.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _311 = xe_uniform_system_constants.flags & 1024u;
    bool _312 = _311 != 0u;
    float _313 = 1.0 / gl_Position.w;
    float _314 = _312 ? gl_Position.w : _313;
    uint _317 = xe_uniform_system_constants.flags & 256u;
    bool _318 = _317 != 0u;
    vec2 _319 = gl_Position.xy * _314;
    bvec2 _320 = bvec2(_318);
    vec2 _321 = mix(gl_Position.xy, _319, _320);
    uint _324 = xe_uniform_system_constants.flags & 512u;
    bool _325 = _324 != 0u;
    float _326 = gl_Position.z * _314;
    float _327 = _325 ? _326 : gl_Position.z;
    vec3 _328 = vec3(_321, _327);
    vec3 _333 = _328 * xe_uniform_system_constants.ndc_scale;
    vec3 _337 = xe_uniform_system_constants.ndc_offset * _314;
    vec3 _338 = _333 + _337;
    vec4 _339 = vec4(_338, _314);
    gl_Position = _339;
}

