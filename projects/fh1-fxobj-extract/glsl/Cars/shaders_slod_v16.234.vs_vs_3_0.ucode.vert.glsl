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
    vec4 float_constants[5];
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
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[3].w + xe_uniform_float_constants.float_constants[3].w;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[4].w + xe_uniform_float_constants.float_constants[4].z;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[1].w + xe_uniform_float_constants.float_constants[1].z;
                }
                uint _145 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_145, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_145 == 0u)
                {
                    _93 = 3211;
                    _94 = _93;
                    continue;
                }
                uvec4 _159 = xe_var_loop_count;
                uint _162 = _159.x - 1u;
                ivec4 _163 = xe_var_loop_address;
                if (_162 != 0u)
                {
                    uvec4 _167 = _159;
                    _167.x = _162;
                    xe_var_loop_count = _167;
                    ivec4 _175 = _163;
                    _175.x = _163.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _175;
                    _93 = 7087;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_159.yzw, 0u);
                xe_var_loop_address = ivec4(_163.yzw, 0);
                uint _188 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_188, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_188 == 0u)
                {
                    _93 = 1163;
                    _94 = _93;
                    continue;
                }
                uvec4 _204 = xe_var_loop_count;
                uint _206 = _204.x - 1u;
                ivec4 _207 = xe_var_loop_address;
                if (_206 != 0u)
                {
                    uvec4 _211 = _204;
                    _211.x = _206;
                    xe_var_loop_count = _211;
                    ivec4 _218 = _207;
                    _218.x = _207.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _218;
                    _93 = 4592;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_204.yzw, 0u);
                xe_var_loop_address = ivec4(_207.yzw, 0);
                uvec4 _228 = xe_var_loop_count;
                uint _230 = _228.x - 1u;
                ivec4 _231 = xe_var_loop_address;
                if (_230 != 0u)
                {
                    uvec4 _235 = _228;
                    _235.x = _230;
                    xe_var_loop_count = _235;
                    ivec4 _242 = _231;
                    _242.x = _231.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _242;
                    _93 = 3247;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_228.yzw, 0u);
                xe_var_loop_address = ivec4(_231.yzw, 0);
                uvec4 _252 = xe_var_loop_count;
                uint _254 = _252.x - 1u;
                ivec4 _255 = xe_var_loop_address;
                if (_254 != 0u)
                {
                    uvec4 _259 = _252;
                    _259.x = _254;
                    xe_var_loop_count = _259;
                    ivec4 _266 = _255;
                    _266.x = _255.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _266;
                    _93 = 3312;
                    _94 = _93;
                    continue;
                }
                xe_var_loop_count = uvec4(_252.yzw, 0u);
                xe_var_loop_address = ivec4(_255.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _281 = xe_uniform_system_constants.flags & 1024u;
    bool _282 = _281 != 0u;
    float _283 = 1.0 / gl_Position.w;
    float _284 = _282 ? gl_Position.w : _283;
    uint _287 = xe_uniform_system_constants.flags & 256u;
    bool _288 = _287 != 0u;
    vec2 _289 = gl_Position.xy * _284;
    bvec2 _290 = bvec2(_288);
    vec2 _291 = mix(gl_Position.xy, _289, _290);
    uint _294 = xe_uniform_system_constants.flags & 512u;
    bool _295 = _294 != 0u;
    float _296 = gl_Position.z * _284;
    float _297 = _295 ? _296 : gl_Position.z;
    vec3 _298 = vec3(_291, _297);
    vec3 _303 = _298 * xe_uniform_system_constants.ndc_scale;
    vec3 _307 = xe_uniform_system_constants.ndc_offset * _284;
    vec3 _308 = _303 + _307;
    vec4 _309 = vec4(_308, _284);
    gl_Position = _309;
}

