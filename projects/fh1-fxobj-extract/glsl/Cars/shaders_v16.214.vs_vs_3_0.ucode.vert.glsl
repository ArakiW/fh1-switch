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
    vec4 float_constants[1];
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
    vec4 xe_var_registers[50];
    xe_var_registers[0] = vec4(0.0);
    xe_var_registers[1] = vec4(0.0);
    xe_var_registers[2] = vec4(0.0);
    xe_var_registers[3] = vec4(0.0);
    xe_var_registers[4] = vec4(0.0);
    xe_var_registers[5] = vec4(0.0);
    xe_var_registers[6] = vec4(0.0);
    xe_var_registers[7] = vec4(0.0);
    xe_var_registers[8] = vec4(0.0);
    xe_var_registers[9] = vec4(0.0);
    xe_var_registers[10] = vec4(0.0);
    xe_var_registers[11] = vec4(0.0);
    xe_var_registers[12] = vec4(0.0);
    xe_var_registers[13] = vec4(0.0);
    xe_var_registers[14] = vec4(0.0);
    xe_var_registers[15] = vec4(0.0);
    xe_var_registers[16] = vec4(0.0);
    xe_var_registers[17] = vec4(0.0);
    xe_var_registers[18] = vec4(0.0);
    xe_var_registers[19] = vec4(0.0);
    xe_var_registers[20] = vec4(0.0);
    xe_var_registers[21] = vec4(0.0);
    xe_var_registers[22] = vec4(0.0);
    xe_var_registers[23] = vec4(0.0);
    xe_var_registers[24] = vec4(0.0);
    xe_var_registers[25] = vec4(0.0);
    xe_var_registers[26] = vec4(0.0);
    xe_var_registers[27] = vec4(0.0);
    xe_var_registers[28] = vec4(0.0);
    xe_var_registers[29] = vec4(0.0);
    xe_var_registers[30] = vec4(0.0);
    xe_var_registers[31] = vec4(0.0);
    xe_var_registers[32] = vec4(0.0);
    xe_var_registers[33] = vec4(0.0);
    xe_var_registers[34] = vec4(0.0);
    xe_var_registers[35] = vec4(0.0);
    xe_var_registers[36] = vec4(0.0);
    xe_var_registers[37] = vec4(0.0);
    xe_var_registers[38] = vec4(0.0);
    xe_var_registers[39] = vec4(0.0);
    xe_var_registers[40] = vec4(0.0);
    xe_var_registers[41] = vec4(0.0);
    xe_var_registers[42] = vec4(0.0);
    xe_var_registers[43] = vec4(0.0);
    xe_var_registers[44] = vec4(0.0);
    xe_var_registers[45] = vec4(0.0);
    xe_var_registers[46] = vec4(0.0);
    xe_var_registers[47] = vec4(0.0);
    xe_var_registers[48] = vec4(0.0);
    xe_var_registers[49] = vec4(0.0);
    uint _194 = uint(gl_VertexIndex);
    uint _198 = (_194 != xe_uniform_system_constants.line_loop_closing_index) ? _194 : 0u;
    bool _204 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _213;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _204)
    {
        _213 = ((_198 >> 8u) & 16711935u) | ((_198 & 16711935u) << 8u);
    }
    else
    {
        _213 = _198;
    }
    uint _221;
    if (_204 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _221 = bitfieldInsert(_213 >> 16u, _213, 16, 16);
    }
    else
    {
        _221 = _213;
    }
    xe_var_registers[0].x = float(clamp((_221 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _240;
    int _241 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_241)
        {
            case 0:
            {
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                    vec3 _263 = xe_uniform_float_constants.float_constants[0].xyw + xe_uniform_float_constants.float_constants[0].zyx;
                    float _268 = floor(xe_uniform_float_constants.float_constants[0].y);
                    float _340 = isnan(-256.0) ? _268 : (isnan(_268) ? (-256.0) : max(_268, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _340 : (isnan(_340) ? 255.0 : min(_340, 255.0)));
                    float _274 = (xe_uniform_float_constants.float_constants[0].y >= xe_uniform_float_constants.float_constants[0].x) ? xe_uniform_float_constants.float_constants[0].y : xe_uniform_float_constants.float_constants[0].x;
                    xe_var_previous_scalar = _274;
                    vec3 _351 = mix(mix(max(_263, vec3(0.0)), vec3(0.0), isnan(_263)), _263, isnan(vec3(0.0)));
                    vec3 _278 = mix(mix(min(_351, vec3(1.0)), vec3(1.0), isnan(_351)), _351, isnan(vec3(1.0)));
                    xe_var_registers[xe_var_loop_address.x] = vec4(_278.x, _278.y, xe_var_registers[xe_var_loop_address.x].z, _278.z);
                    float _362 = isnan(0.0) ? _274 : (isnan(_274) ? 0.0 : max(_274, 0.0));
                    float _282 = isnan(1.0) ? _362 : (isnan(_362) ? 1.0 : min(_362, 1.0));
                    vec4 _283 = xe_var_registers[49];
                    _283.x = _282;
                    _283.w = _282;
                    xe_var_registers[49] = _283;
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].x + xe_uniform_float_constants.float_constants[0].y;
                }
                uint _294 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_294, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_294 == 0u)
                {
                    _240 = 7371;
                    _241 = _240;
                    continue;
                }
                break;
            }
        }
        break;
    }
    uint _313 = xe_uniform_system_constants.flags & 1024u;
    bool _314 = _313 != 0u;
    float _315 = 1.0 / gl_Position.w;
    float _316 = _314 ? gl_Position.w : _315;
    uint _319 = xe_uniform_system_constants.flags & 256u;
    bool _320 = _319 != 0u;
    vec2 _321 = gl_Position.xy * _316;
    bvec2 _322 = bvec2(_320);
    vec2 _323 = mix(gl_Position.xy, _321, _322);
    uint _326 = xe_uniform_system_constants.flags & 512u;
    bool _327 = _326 != 0u;
    float _328 = gl_Position.z * _316;
    float _329 = _327 ? _328 : gl_Position.z;
    vec3 _330 = vec3(_323, _329);
    vec3 _334 = _330 * xe_uniform_system_constants.ndc_scale;
    vec3 _337 = xe_uniform_system_constants.ndc_offset * _316;
    vec3 _338 = _334 + _337;
    vec4 _339 = vec4(_338, _316);
    gl_Position = _339;
}

