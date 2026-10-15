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
    highp vec4 xe_var_registers[35];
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
    int _162;
    int _163 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_163)
        {
            case 0:
            {
                uint _169 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_169, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_169 == 0u)
                {
                    _162 = 784;
                    _163 = _162;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if ((xe_uniform_bool_loop_constants.bool_constants[0].z & 16777216u) != 0u)
                {
                    xe_var_tfetch_gradients_v = xe_var_registers[1].ywx;
                    if (xe_var_predicate)
                    {
                        highp float _206 = float(xe_var_registers[xe_var_loop_address.x + 52].w > 0.0);
                        xe_var_previous_scalar = _206;
                        highp vec4 _208 = xe_var_registers[32];
                        _208.y = _206;
                        xe_var_registers[32] = _208;
                    }
                    highp vec4 _220 = xe_var_registers[13];
                    bool _222 = _220.x > 0.0;
                    xe_var_predicate = _222;
                    highp float _223 = _222 ? 0.0 : 1.0;
                    xe_var_previous_scalar = _223;
                    highp vec4 _225 = xe_var_registers[34];
                    _225.x = xe_uniform_float_constants.float_constants[32].x + (-xe_uniform_float_constants.float_constants[10].z);
                    xe_var_registers[34] = _225;
                    int _230 = xe_var_loop_address.x + 45;
                    highp vec4 _232 = xe_var_registers[_230];
                    _232.y = _223;
                    _232.z = _223;
                    xe_var_registers[_230] = _232;
                    int _245 = int(xe_uniform_fetch_constants.fetch_constants[11].z >> 2u) + (int(floor(xe_var_registers[1].x)) * 32);
                    xe_var_vfetch_address = _245;
                    int _247 = _245 + 883488;
                    uint _254 = xe_uniform_fetch_constants.fetch_constants[11].w & 3u;
                    bool _259 = _254 == 2u;
                    uint _268;
                    if ((_254 == 1u) || _259)
                    {
                        _268 = ((xe_shared_memory.shared_memory[_247] >> 8u) & 16711935u) | ((xe_shared_memory.shared_memory[_247] & 16711935u) << 8u);
                    }
                    else
                    {
                        _268 = xe_shared_memory.shared_memory[_247];
                    }
                    uint _275;
                    if (_259 || (_254 == 3u))
                    {
                        _275 = bitfieldInsert(_268 >> 16u, _268, 16, 16);
                    }
                    else
                    {
                        _275 = _268;
                    }
                    highp vec2 _278 = unpackHalf2x16(_275) * 2.3283064365386962890625e-10;
                    xe_var_registers[xe_var_loop_address.x + 18] = vec4(vec2(0.0, 1.0).y, _278.y, _278.x, vec2(0.0, 1.0).y);
                    break;
                }
                uint _287 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].y, 0, 8);
                xe_var_loop_count = uvec4(_287, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_287 == 0u)
                {
                    _162 = 3440;
                    _163 = _162;
                    continue;
                }
                break;
            }
        }
        break;
    }
}

