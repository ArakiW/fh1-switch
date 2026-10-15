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
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[154].w)) + (-abs(xe_uniform_float_constants.float_constants[154].x));
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[32].w + xe_uniform_float_constants.float_constants[32].x;
                    if (!xe_var_predicate)
                    {
                        xe_var_previous_scalar = xe_uniform_float_constants.float_constants[156].z + xe_uniform_float_constants.float_constants[156].x;
                    }
                }
                uint _155 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_155, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_155 == 0u)
                {
                    _93 = 3211;
                    _94 = _93;
                    continue;
                }
                uvec4 _169 = xe_var_loop_count;
                uint _172 = _169.x - 1u;
                ivec4 _173 = xe_var_loop_address;
                if (_172 != 0u)
                {
                    uvec4 _177 = _169;
                    _177.x = _172;
                    xe_var_loop_count = _177;
                    ivec4 _185 = _173;
                    _185.x = _173.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _185;
                    _93 = 7087;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_169.yzw, 0u);
                xe_var_loop_address = ivec4(_173.yzw, 0);
                uvec4 _195 = xe_var_loop_count;
                uint _197 = _195.x - 1u;
                ivec4 _198 = xe_var_loop_address;
                if (_197 != 0u)
                {
                    uvec4 _202 = _195;
                    _202.x = _197;
                    xe_var_loop_count = _202;
                    ivec4 _209 = _198;
                    _209.x = _198.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _209;
                    _93 = 3298;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_195.yzw, 0u);
                xe_var_loop_address = ivec4(_198.yzw, 0);
                uint _222 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_222, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_222 == 0u)
                {
                    _93 = 1163;
                    _94 = _93;
                    continue;
                }
                uvec4 _238 = xe_var_loop_count;
                uint _240 = _238.x - 1u;
                ivec4 _241 = xe_var_loop_address;
                if (_240 != 0u)
                {
                    uvec4 _245 = _238;
                    _245.x = _240;
                    xe_var_loop_count = _245;
                    ivec4 _252 = _241;
                    _252.x = _241.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _252;
                    _93 = 4592;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_238.yzw, 0u);
                xe_var_loop_address = ivec4(_241.yzw, 0);
                uvec4 _262 = xe_var_loop_count;
                uint _264 = _262.x - 1u;
                ivec4 _265 = xe_var_loop_address;
                if (_264 != 0u)
                {
                    uvec4 _269 = _262;
                    _269.x = _264;
                    xe_var_loop_count = _269;
                    ivec4 _276 = _265;
                    _276.x = _265.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _276;
                    _93 = 3247;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_262.yzw, 0u);
                xe_var_loop_address = ivec4(_265.yzw, 0);
                uvec4 _286 = xe_var_loop_count;
                uint _288 = _286.x - 1u;
                ivec4 _289 = xe_var_loop_address;
                if (_288 != 0u)
                {
                    uvec4 _293 = _286;
                    _293.x = _288;
                    xe_var_loop_count = _293;
                    ivec4 _300 = _289;
                    _300.x = _289.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _300;
                    _93 = 3312;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_286.yzw, 0u);
                xe_var_loop_address = ivec4(_289.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _315 = xe_uniform_system_constants.flags & 1024u;
    bool _316 = _315 != 0u;
    float _317 = 1.0 / gl_Position.w;
    float _318 = _316 ? gl_Position.w : _317;
    uint _320 = xe_uniform_system_constants.flags & 256u;
    bool _321 = _320 != 0u;
    vec2 _322 = gl_Position.xy * _318;
    bvec2 _323 = bvec2(_321);
    vec2 _324 = mix(gl_Position.xy, _322, _323);
    uint _327 = xe_uniform_system_constants.flags & 512u;
    bool _328 = _327 != 0u;
    float _329 = gl_Position.z * _318;
    float _330 = _328 ? _329 : gl_Position.z;
    vec3 _331 = vec3(_324, _330);
    vec3 _336 = _331 * xe_uniform_system_constants.ndc_scale;
    vec3 _340 = xe_uniform_system_constants.ndc_offset * _318;
    vec3 _341 = _336 + _340;
    vec4 _342 = vec4(_341, _318);
    gl_Position = _342;
}

