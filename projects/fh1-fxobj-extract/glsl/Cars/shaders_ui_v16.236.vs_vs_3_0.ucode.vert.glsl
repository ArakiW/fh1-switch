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
    vec4 float_constants[256];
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
    int _93;
    int _94 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_94)
        {
            case 0:
            {
                uint _102 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_102, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_102 == 0u)
                {
                    _93 = 203;
                    _94 = _93;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    int _128 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_128].w)) + (-abs(xe_uniform_float_constants.float_constants[_128].x));
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                }
                uint _152 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_152, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_152 == 0u)
                {
                    _93 = 3211;
                    _94 = _93;
                    continue;
                }
                uvec4 _166 = xe_var_loop_count;
                uint _169 = _166.x - 1u;
                ivec4 _170 = xe_var_loop_address;
                if (_169 != 0u)
                {
                    uvec4 _174 = _166;
                    _174.x = _169;
                    xe_var_loop_count = _174;
                    ivec4 _182 = _170;
                    _182.x = _170.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _182;
                    _93 = 7087;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_166.yzw, 0u);
                xe_var_loop_address = ivec4(_170.yzw, 0);
                uvec4 _192 = xe_var_loop_count;
                uint _194 = _192.x - 1u;
                ivec4 _195 = xe_var_loop_address;
                if (_194 != 0u)
                {
                    uvec4 _199 = _192;
                    _199.x = _194;
                    xe_var_loop_count = _199;
                    ivec4 _206 = _195;
                    _206.x = _195.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _206;
                    _93 = 3298;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_192.yzw, 0u);
                xe_var_loop_address = ivec4(_195.yzw, 0);
                uint _219 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_219, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_219 == 0u)
                {
                    _93 = 1163;
                    _94 = _93;
                    continue;
                }
                uvec4 _235 = xe_var_loop_count;
                uint _237 = _235.x - 1u;
                ivec4 _238 = xe_var_loop_address;
                if (_237 != 0u)
                {
                    uvec4 _242 = _235;
                    _242.x = _237;
                    xe_var_loop_count = _242;
                    ivec4 _249 = _238;
                    _249.x = _238.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _249;
                    _93 = 4592;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_235.yzw, 0u);
                xe_var_loop_address = ivec4(_238.yzw, 0);
                uvec4 _259 = xe_var_loop_count;
                uint _261 = _259.x - 1u;
                ivec4 _262 = xe_var_loop_address;
                if (_261 != 0u)
                {
                    uvec4 _266 = _259;
                    _266.x = _261;
                    xe_var_loop_count = _266;
                    ivec4 _273 = _262;
                    _273.x = _262.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _273;
                    _93 = 3247;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_259.yzw, 0u);
                xe_var_loop_address = ivec4(_262.yzw, 0);
                uvec4 _283 = xe_var_loop_count;
                uint _285 = _283.x - 1u;
                ivec4 _286 = xe_var_loop_address;
                if (_285 != 0u)
                {
                    uvec4 _290 = _283;
                    _290.x = _285;
                    xe_var_loop_count = _290;
                    ivec4 _297 = _286;
                    _297.x = _286.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _297;
                    _93 = 3312;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_283.yzw, 0u);
                xe_var_loop_address = ivec4(_286.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _312 = xe_uniform_system_constants.flags & 1024u;
    bool _313 = _312 != 0u;
    float _314 = 1.0 / gl_Position.w;
    float _315 = _313 ? gl_Position.w : _314;
    uint _317 = xe_uniform_system_constants.flags & 256u;
    bool _318 = _317 != 0u;
    vec2 _319 = gl_Position.xy * _315;
    bvec2 _320 = bvec2(_318);
    vec2 _321 = mix(gl_Position.xy, _319, _320);
    uint _324 = xe_uniform_system_constants.flags & 512u;
    bool _325 = _324 != 0u;
    float _326 = gl_Position.z * _315;
    float _327 = _325 ? _326 : gl_Position.z;
    vec3 _328 = vec3(_321, _327);
    vec3 _333 = _328 * xe_uniform_system_constants.ndc_scale;
    vec3 _337 = xe_uniform_system_constants.ndc_offset * _315;
    vec3 _338 = _333 + _337;
    vec4 _339 = vec4(_338, _315);
    gl_Position = _339;
}

