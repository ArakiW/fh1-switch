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
    highp vec4 float_constants[1];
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
    highp vec4 xe_var_registers[48];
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
    int _187;
    int _188 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_188)
        {
            case 0:
            {
                highp vec4 _194 = -xe_uniform_float_constants.float_constants[0];
                highp float _195 = _194.x;
                highp float _196 = _194.y;
                highp float _197 = isnan(_196) ? _195 : (isnan(_195) ? _196 : max(_195, _196));
                highp float _198 = _194.z;
                highp float _199 = isnan(_198) ? _197 : (isnan(_197) ? _198 : max(_197, _198));
                int _202 = xe_var_loop_address.x + 3;
                highp vec4 _204 = xe_var_registers[_202];
                highp float _206 = -_204.x;
                highp float _208 = -_204.w;
                highp float _209 = floor(_206);
                highp float _312 = isnan(-256.0) ? _209 : (isnan(_209) ? (-256.0) : max(_209, -256.0));
                xe_var_address_register = int(isnan(255.0) ? _312 : (isnan(_312) ? 255.0 : min(_312, 255.0)));
                highp float _215 = (_206 >= _208) ? _206 : _208;
                xe_var_previous_scalar = _215;
                highp float _323 = isnan(0.0) ? _199 : (isnan(_199) ? 0.0 : max(_199, 0.0));
                highp float _217 = isnan(1.0) ? _323 : (isnan(_323) ? 1.0 : min(_323, 1.0));
                highp vec4 _218 = xe_var_registers[46];
                _218.x = _217;
                _218.z = _217;
                xe_var_registers[46] = _218;
                highp float _334 = isnan(0.0) ? _215 : (isnan(_215) ? 0.0 : max(_215, 0.0));
                highp float _222 = isnan(1.0) ? _334 : (isnan(_334) ? 1.0 : min(_334, 1.0));
                highp vec4 _223 = xe_var_registers[47];
                _223.x = _222;
                _223.y = _222;
                _223.z = _222;
                xe_var_registers[47] = _223;
                uvec4 _227 = xe_var_loop_count;
                uint _229 = _227.x - 1u;
                ivec4 _230 = xe_var_loop_address;
                if (_229 != 0u)
                {
                    uvec4 _234 = _227;
                    _234.x = _229;
                    xe_var_loop_count = _234;
                    ivec4 _241 = _230;
                    _241.x = _230.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _241;
                    _187 = 3844;
                    _188 = _187;
                    continue;
                }
                xe_var_loop_count = uvec4(_227.yzw, 0u);
                xe_var_loop_address = ivec4(_230.yzw, 0);
                uvec4 _251 = xe_var_loop_count;
                uint _253 = _251.x - 1u;
                ivec4 _254 = xe_var_loop_address;
                if (_253 != 0u)
                {
                    uvec4 _258 = _251;
                    _258.x = _253;
                    xe_var_loop_count = _258;
                    ivec4 _265 = _254;
                    _265.x = _254.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].x), 16, 8);
                    xe_var_loop_address = _265;
                    _187 = 1156;
                    _188 = _187;
                    continue;
                }
                xe_var_loop_count = uvec4(_251.yzw, 0u);
                xe_var_loop_address = ivec4(_254.yzw, 0);
                uvec4 _275 = xe_var_loop_count;
                uint _277 = _275.x - 1u;
                ivec4 _278 = xe_var_loop_address;
                if (_277 != 0u)
                {
                    uvec4 _282 = _275;
                    _282.x = _277;
                    xe_var_loop_count = _282;
                    ivec4 _289 = _278;
                    _289.x = _278.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].x), 16, 8);
                    xe_var_loop_address = _289;
                    _187 = 1156;
                    _188 = _187;
                    continue;
                }
                xe_var_loop_count = uvec4(_275.yzw, 0u);
                xe_var_loop_address = ivec4(_278.yzw, 0);
                SPIRV_CROSS_BRANCH
                if (xe_var_predicate)
                {
                    _187 = 3658;
                    _188 = _187;
                    continue;
                }
                break;
            }
        }
        break;
    }
}

