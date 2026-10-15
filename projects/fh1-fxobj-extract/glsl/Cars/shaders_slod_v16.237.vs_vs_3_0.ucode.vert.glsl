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
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[136].w) + abs(xe_uniform_float_constants.float_constants[136].x);
                    float _140 = floor(xe_uniform_float_constants.float_constants[2].y);
                    float _323 = isnan(-256.0) ? _140 : (isnan(_140) ? (-256.0) : max(_140, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _323 : (isnan(_323) ? 255.0 : min(_323, 255.0)));
                    xe_var_previous_scalar = (xe_uniform_float_constants.float_constants[2].y >= xe_uniform_float_constants.float_constants[2].x) ? xe_uniform_float_constants.float_constants[2].y : xe_uniform_float_constants.float_constants[2].x;
                    int _148 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-xe_uniform_float_constants.float_constants[_148].w) + (-xe_uniform_float_constants.float_constants[_148].x);
                }
                uint _159 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_159, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_159 == 0u)
                {
                    _93 = 3211;
                    _94 = _93;
                    continue;
                }
                uvec4 _173 = xe_var_loop_count;
                uint _176 = _173.x - 1u;
                ivec4 _177 = xe_var_loop_address;
                if (_176 != 0u)
                {
                    uvec4 _181 = _173;
                    _181.x = _176;
                    xe_var_loop_count = _181;
                    ivec4 _189 = _177;
                    _189.x = _177.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _189;
                    _93 = 7087;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_173.yzw, 0u);
                xe_var_loop_address = ivec4(_177.yzw, 0);
                uint _202 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_202, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_202 == 0u)
                {
                    _93 = 1163;
                    _94 = _93;
                    continue;
                }
                uvec4 _218 = xe_var_loop_count;
                uint _220 = _218.x - 1u;
                ivec4 _221 = xe_var_loop_address;
                if (_220 != 0u)
                {
                    uvec4 _225 = _218;
                    _225.x = _220;
                    xe_var_loop_count = _225;
                    ivec4 _232 = _221;
                    _232.x = _221.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _232;
                    _93 = 4592;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_218.yzw, 0u);
                xe_var_loop_address = ivec4(_221.yzw, 0);
                uvec4 _242 = xe_var_loop_count;
                uint _244 = _242.x - 1u;
                ivec4 _245 = xe_var_loop_address;
                if (_244 != 0u)
                {
                    uvec4 _249 = _242;
                    _249.x = _244;
                    xe_var_loop_count = _249;
                    ivec4 _256 = _245;
                    _256.x = _245.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _256;
                    _93 = 3247;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_242.yzw, 0u);
                xe_var_loop_address = ivec4(_245.yzw, 0);
                uvec4 _266 = xe_var_loop_count;
                uint _268 = _266.x - 1u;
                ivec4 _269 = xe_var_loop_address;
                if (_268 != 0u)
                {
                    uvec4 _273 = _266;
                    _273.x = _268;
                    xe_var_loop_count = _273;
                    ivec4 _280 = _269;
                    _280.x = _269.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _280;
                    _93 = 3312;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_266.yzw, 0u);
                xe_var_loop_address = ivec4(_269.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _295 = xe_uniform_system_constants.flags & 1024u;
    bool _296 = _295 != 0u;
    float _297 = 1.0 / gl_Position.w;
    float _298 = _296 ? gl_Position.w : _297;
    uint _300 = xe_uniform_system_constants.flags & 256u;
    bool _301 = _300 != 0u;
    vec2 _302 = gl_Position.xy * _298;
    bvec2 _303 = bvec2(_301);
    vec2 _304 = mix(gl_Position.xy, _302, _303);
    uint _307 = xe_uniform_system_constants.flags & 512u;
    bool _308 = _307 != 0u;
    float _309 = gl_Position.z * _298;
    float _310 = _308 ? _309 : gl_Position.z;
    vec3 _311 = vec3(_304, _310);
    vec3 _316 = _311 * xe_uniform_system_constants.ndc_scale;
    vec3 _320 = xe_uniform_system_constants.ndc_offset * _298;
    vec3 _321 = _316 + _320;
    vec4 _322 = vec4(_321, _298);
    gl_Position = _322;
}

