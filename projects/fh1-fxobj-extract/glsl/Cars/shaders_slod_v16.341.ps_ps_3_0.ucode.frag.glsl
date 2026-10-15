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
    highp vec4 xe_var_registers[33];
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
    SPIRV_CROSS_LOOP
    for (;;)
    {
        highp vec3 _165 = abs(xe_uniform_float_constants.float_constants[174].yzw);
        highp vec3 _167 = abs(xe_var_registers[25].yxx);
        highp vec3 _169 = mix(_167, _165, lessThan(_165, _167));
        highp vec4 _173 = xe_var_registers[xe_var_loop_address.x];
        highp float _175 = abs(_173.y);
        highp float _177 = abs(_173.x);
        highp float _178 = floor(_175);
        highp float _296 = isnan(-256.0) ? _178 : (isnan(_178) ? (-256.0) : max(_178, -256.0));
        xe_var_address_register = int(isnan(255.0) ? _296 : (isnan(_296) ? 255.0 : min(_296, 255.0)));
        highp float _184 = (_175 >= _177) ? _175 : _177;
        xe_var_previous_scalar = _184;
        int _187 = xe_var_loop_address.x + 16;
        highp vec3 _307 = mix(mix(max(_169, vec3(0.0)), vec3(0.0), isnan(_169)), _169, isnan(vec3(0.0)));
        highp vec3 _189 = mix(mix(min(_307, vec3(1.0)), vec3(1.0), isnan(_307)), _307, isnan(vec3(1.0)));
        xe_var_registers[_187] = vec4(xe_var_registers[_187].x, _189.x, _189.y, _189.z);
        int _195 = xe_var_loop_address.x + 34;
        highp float _318 = isnan(0.0) ? _184 : (isnan(_184) ? 0.0 : max(_184, 0.0));
        highp float _197 = isnan(1.0) ? _318 : (isnan(_318) ? 1.0 : min(_318, 1.0));
        highp vec4 _198 = xe_var_registers[_195];
        _198.y = _197;
        _198.w = _197;
        xe_var_registers[_195] = _198;
        int _203 = xe_var_address_register + 136;
        xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_203].y)) + (-abs(xe_uniform_float_constants.float_constants[_203].x));
        highp vec2 _219 = abs(xe_uniform_float_constants.float_constants[157].zw);
        highp vec2 _221 = abs(xe_var_registers[25].xx);
        highp vec2 _223 = mix(_221, _219, lessThan(_219, _221));
        highp vec4 _225 = xe_var_registers[0];
        highp float _227 = abs(_225.y);
        highp float _229 = abs(_225.x);
        highp float _230 = floor(_227);
        highp float _329 = isnan(-256.0) ? _230 : (isnan(_230) ? (-256.0) : max(_230, -256.0));
        xe_var_address_register = int(isnan(255.0) ? _329 : (isnan(_329) ? 255.0 : min(_329, 255.0)));
        highp float _234 = (_227 >= _229) ? _227 : _229;
        xe_var_previous_scalar = _234;
        highp vec2 _340 = mix(mix(max(_223, vec2(0.0)), vec2(0.0), isnan(_223)), _223, isnan(vec2(0.0)));
        highp vec2 _236 = mix(mix(min(_340, vec2(1.0)), vec2(1.0), isnan(_340)), _340, isnan(vec2(1.0)));
        xe_var_registers[32] = vec4(xe_var_registers[32].x, xe_var_registers[32].y, _236.x, _236.y);
        int _242 = xe_var_loop_address.x + 38;
        highp float _351 = isnan(0.0) ? _234 : (isnan(_234) ? 0.0 : max(_234, 0.0));
        highp float _244 = isnan(1.0) ? _351 : (isnan(_351) ? 1.0 : min(_351, 1.0));
        highp vec4 _245 = xe_var_registers[_242];
        _245.y = _244;
        _245.w = _244;
        xe_var_registers[_242] = _245;
        int _249 = xe_var_address_register + 136;
        xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_249].y)) + (-abs(xe_uniform_float_constants.float_constants[_249].x));
        highp vec3 _269 = abs(xe_var_registers[xe_var_loop_address.x + 24].zyx);
        highp vec3 _271 = mix(_269, xe_uniform_float_constants.float_constants[172].xyw, lessThan(xe_uniform_float_constants.float_constants[172].xyw, _269));
        highp vec4 _273 = xe_var_registers[0];
        highp float _275 = abs(_273.y);
        highp float _277 = abs(_273.x);
        highp float _278 = floor(_275);
        highp float _362 = isnan(-256.0) ? _278 : (isnan(_278) ? (-256.0) : max(_278, -256.0));
        xe_var_address_register = int(isnan(255.0) ? _362 : (isnan(_362) ? 255.0 : min(_362, 255.0)));
        highp float _282 = (_275 >= _277) ? _275 : _277;
        xe_var_previous_scalar = _282;
        int _285 = xe_var_loop_address.x + 32;
        highp vec3 _373 = mix(mix(max(_271, vec3(0.0)), vec3(0.0), isnan(_271)), _271, isnan(vec3(0.0)));
        highp vec3 _287 = mix(mix(min(_373, vec3(1.0)), vec3(1.0), isnan(_373)), _373, isnan(vec3(1.0)));
        xe_var_registers[_285] = vec4(_287.x, _287.y, xe_var_registers[_285].z, _287.z);
        highp float _384 = isnan(0.0) ? _282 : (isnan(_282) ? 0.0 : max(_282, 0.0));
        highp float _292 = isnan(1.0) ? _384 : (isnan(_384) ? 1.0 : min(_384, 1.0));
        highp vec4 _293 = xe_var_registers[36];
        _293.x = _292;
        _293.w = _292;
        xe_var_registers[36] = _293;
        break;
    }
}

