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
    highp vec4 xe_var_registers[37];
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
    SPIRV_CROSS_LOOP
    for (;;)
    {
        highp vec3 _175 = abs(xe_uniform_float_constants.float_constants[0].yzw) + abs(xe_uniform_float_constants.float_constants[0].yxx);
        highp float _179 = abs(xe_uniform_float_constants.float_constants[33].y);
        highp float _181 = abs(xe_uniform_float_constants.float_constants[33].x);
        highp float _182 = floor(_179);
        highp float _265 = isnan(-256.0) ? _182 : (isnan(_182) ? (-256.0) : max(_182, -256.0));
        xe_var_address_register = int(isnan(255.0) ? _265 : (isnan(_265) ? 255.0 : min(_265, 255.0)));
        highp float _188 = (_179 >= _181) ? _179 : _181;
        xe_var_previous_scalar = _188;
        int _191 = xe_var_loop_address.x + 16;
        highp vec3 _276 = mix(mix(max(_175, vec3(0.0)), vec3(0.0), isnan(_175)), _175, isnan(vec3(0.0)));
        highp vec3 _193 = mix(mix(min(_276, vec3(1.0)), vec3(1.0), isnan(_276)), _276, isnan(vec3(1.0)));
        xe_var_registers[_191] = vec4(xe_var_registers[_191].x, _193.x, _193.y, _193.z);
        int _198 = xe_var_loop_address.x + 34;
        highp float _287 = isnan(0.0) ? _188 : (isnan(_188) ? 0.0 : max(_188, 0.0));
        highp float _200 = isnan(1.0) ? _287 : (isnan(_287) ? 1.0 : min(_287, 1.0));
        highp vec4 _201 = xe_var_registers[_198];
        _201.y = _200;
        _201.w = _200;
        xe_var_registers[_198] = _201;
        xe_var_previous_scalar = xe_uniform_float_constants.float_constants[23].w + xe_uniform_float_constants.float_constants[23].w;
        xe_var_previous_scalar = abs(xe_var_registers[0].w) + abs(xe_var_registers[0].x);
        xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].y);
        highp vec2 _229 = abs(xe_uniform_float_constants.float_constants[97].xw);
        highp vec2 _232 = abs(xe_uniform_float_constants.float_constants[44].zx);
        xe_var_predicate = (_229.y == 0.0) && (_232.y > 0.0);
        highp float _237 = _229.x;
        highp float _249 = abs(xe_uniform_float_constants.float_constants[208].y);
        highp float _251 = abs(xe_uniform_float_constants.float_constants[208].w);
        highp float _253 = (_249 >= _251) ? _249 : _251;
        xe_var_previous_scalar = _253;
        int _256 = xe_var_loop_address.x + 1;
        highp vec4 _258 = xe_var_registers[_256];
        _258.x = (((_237 == 0.0) && (_232.x > 0.0)) ? (-1.0) : _237) + 1.0;
        xe_var_registers[_256] = _258;
        highp float _298 = isnan(0.0) ? _253 : (isnan(_253) ? 0.0 : max(_253, 0.0));
        highp float _261 = isnan(1.0) ? _298 : (isnan(_298) ? 1.0 : min(_298, 1.0));
        highp vec4 _262 = xe_var_registers[44];
        _262.y = _261;
        _262.z = _261;
        xe_var_registers[44] = _262;
        break;
    }
}

