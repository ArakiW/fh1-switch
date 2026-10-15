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
    highp vec4 xe_var_registers[13];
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
    int _118;
    int _119 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_119)
        {
            case 0:
            {
                xe_var_previous_scalar = xe_uniform_float_constants.float_constants[65].w + xe_uniform_float_constants.float_constants[65].x;
                uvec4 _129 = xe_var_loop_count;
                uint _132 = _129.x - 1u;
                ivec4 _133 = xe_var_loop_address;
                if (_132 != 0u)
                {
                    uvec4 _137 = _129;
                    _137.x = _132;
                    xe_var_loop_count = _137;
                    ivec4 _145 = _133;
                    _145.x = _133.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _145;
                    _118 = 3845;
                    _119 = _118;
                    continue;
                }
                xe_var_loop_count = uvec4(_129.yzw, 0u);
                xe_var_loop_address = ivec4(_133.yzw, 0);
                uvec4 _155 = xe_var_loop_count;
                uint _157 = _155.x - 1u;
                ivec4 _158 = xe_var_loop_address;
                if (_157 != 0u)
                {
                    uvec4 _162 = _155;
                    _162.x = _157;
                    xe_var_loop_count = _162;
                    ivec4 _169 = _158;
                    _169.x = _158.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].y), 16, 8);
                    xe_var_loop_address = _169;
                    _118 = 1413;
                    _119 = _118;
                    continue;
                }
                xe_var_loop_count = uvec4(_155.yzw, 0u);
                xe_var_loop_address = ivec4(_158.yzw, 0);
                uvec4 _179 = xe_var_loop_count;
                uint _181 = _179.x - 1u;
                ivec4 _182 = xe_var_loop_address;
                if (_181 != 0u)
                {
                    uvec4 _186 = _179;
                    _186.x = _181;
                    xe_var_loop_count = _186;
                    ivec4 _193 = _182;
                    _193.x = _182.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].y), 16, 8);
                    xe_var_loop_address = _193;
                    _118 = 1413;
                    _119 = _118;
                    continue;
                }
                xe_var_loop_count = uvec4(_179.yzw, 0u);
                xe_var_loop_address = ivec4(_182.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (!xe_var_predicate)
                {
                    xe_var_previous_scalar = abs(xe_uniform_float_constants.float_constants[0].w) + abs(xe_uniform_float_constants.float_constants[0].x);
                    xe_var_tfetch_gradients_v = xe_var_registers[12].xxx;
                    xe_var_vfetch_address = int(xe_uniform_fetch_constants.fetch_constants[0].x >> 2u);
                    xe_var_registers[0] = vec4(0.0);
                    xe_var_previous_scalar = xe_uniform_float_constants.float_constants[156].y + xe_uniform_float_constants.float_constants[156].x;
                }
                break;
            }
        }
        break;
    }
}

