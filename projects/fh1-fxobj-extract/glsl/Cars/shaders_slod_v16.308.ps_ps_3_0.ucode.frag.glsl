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
    highp vec4 xe_var_registers[53];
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
    xe_var_registers[50] = vec4(0.0);
    xe_var_registers[51] = vec4(0.0);
    xe_var_registers[52] = vec4(0.0);
    int _198;
    int _199 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_199)
        {
            case 0:
            {
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[1].x & 2097152u) != 0u)
                {
                    highp float _227 = (-abs(xe_uniform_float_constants.float_constants[xe_var_loop_address.x + 42].z)) + (-abs(xe_uniform_float_constants.float_constants[xe_var_loop_address.x + 200].y));
                    int _230 = xe_var_loop_address.x + 7;
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[_230].w) + abs(xe_uniform_float_constants.float_constants[_230].z);
                    highp float _392 = isnan(0.0) ? _227 : (isnan(_227) ? 0.0 : max(_227, 0.0));
                    highp vec4 _240 = xe_var_registers[52];
                    _240.y = isnan(1.0) ? _392 : (isnan(_392) ? 1.0 : min(_392, 1.0));
                    xe_var_registers[52] = _240;
                    highp vec3 _254 = vec3(notEqual(-abs(xe_uniform_float_constants.float_constants[2].xzy), abs(xe_uniform_float_constants.float_constants[xe_var_address_register + 200].wwx)));
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[xe_var_address_register + 7].w) + xe_var_previous_scalar;
                    highp vec3 _403 = mix(mix(max(_254, vec3(0.0)), vec3(0.0), isnan(_254)), _254, isnan(vec3(0.0)));
                    highp vec3 _264 = mix(mix(min(_403, vec3(1.0)), vec3(1.0), isnan(_403)), _403, isnan(vec3(1.0)));
                    xe_var_registers[52] = vec4(_264.x, _264.y, _264.z, xe_var_registers[52].w);
                    if (!xe_var_predicate)
                    {
                        xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[7].w)) + xe_var_previous_scalar;
                    }
                    break;
                }
                uvec4 _277 = xe_var_loop_count;
                uint _280 = _277.x - 1u;
                ivec4 _281 = xe_var_loop_address;
                if ((_280 != 0u) && xe_var_predicate)
                {
                    uvec4 _287 = _277;
                    _287.x = _280;
                    xe_var_loop_count = _287;
                    ivec4 _294 = _281;
                    _294.x = _281.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[7].w), 16, 8);
                    xe_var_loop_address = _294;
                    _198 = 0;
                    _199 = _198;
                    continue;
                }
                xe_var_loop_count = uvec4(_277.yzw, 0u);
                xe_var_loop_address = ivec4(_281.yzw, 0);
                uint _306 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_306, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_306 == 0u)
                {
                    _198 = 1685;
                    _199 = _198;
                    continue;
                }
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[0].w + xe_uniform_float_constants.float_constants[0].x;
                break;
            }
        }
        break;
    }
}

