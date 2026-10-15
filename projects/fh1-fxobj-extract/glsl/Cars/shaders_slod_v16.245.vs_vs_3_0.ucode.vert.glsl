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
    vec4 xe_var_registers[17];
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
    uint _128 = uint(gl_VertexIndex);
    uint _132 = (_128 != xe_uniform_system_constants.line_loop_closing_index) ? _128 : 0u;
    bool _139 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _148;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _139)
    {
        _148 = ((_132 >> 8u) & 16711935u) | ((_132 & 16711935u) << 8u);
    }
    else
    {
        _148 = _132;
    }
    uint _156;
    if (_139 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _156 = bitfieldInsert(_148 >> 16u, _148, 16, 16);
    }
    else
    {
        _156 = _148;
    }
    xe_var_registers[0].x = float(clamp((_156 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    int _175;
    int _176 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_176)
        {
            case 0:
            {
                uint _182 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_182, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_182 == 0u)
                {
                    _175 = 203;
                    _176 = _175;
                    continue;
                }
                SPIRV_CROSS_BRANCH
                if (!((xe_uniform_bool_loop_constants.bool_constants[1].w & 262144u) != 0u))
                {
                    int _207 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_207].y)) + (-abs(xe_uniform_float_constants.float_constants[_207].x));
                    vec3 _228 = abs(xe_uniform_float_constants.float_constants[173].xzw);
                    vec3 _231 = mix(xe_var_registers[xe_var_loop_address.x + 43].zxx, _228, lessThan(_228, xe_var_registers[xe_var_loop_address.x + 43].zxx));
                    vec4 _233 = xe_var_registers[16];
                    float _235 = abs(_233.y);
                    float _237 = abs(_233.x);
                    float _238 = floor(_235);
                    float _434 = isnan(-256.0) ? _238 : (isnan(_238) ? (-256.0) : max(_238, -256.0));
                    xe_var_address_register = int(isnan(255.0) ? _434 : (isnan(_434) ? 255.0 : min(_434, 255.0)));
                    float _244 = (_235 >= _237) ? _235 : _237;
                    xe_var_previous_scalar = _244;
                    vec3 _445 = mix(mix(max(_231, vec3(0.0)), vec3(0.0), isnan(_231)), _231, isnan(vec3(0.0)));
                    vec3 _248 = mix(mix(min(_445, vec3(1.0)), vec3(1.0), isnan(_445)), _445, isnan(vec3(1.0)));
                    xe_var_registers[xe_var_loop_address.x] = vec4(_248.x, xe_var_registers[xe_var_loop_address.x].y, _248.y, _248.z);
                    int _254 = xe_var_loop_address.x + 42;
                    float _456 = isnan(0.0) ? _244 : (isnan(_244) ? 0.0 : max(_244, 0.0));
                    float _256 = isnan(1.0) ? _456 : (isnan(_456) ? 1.0 : min(_456, 1.0));
                    vec4 _257 = xe_var_registers[_254];
                    _257.y = _256;
                    _257.w = _256;
                    xe_var_registers[_254] = _257;
                    int _261 = xe_var_address_register + 136;
                    xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_261].w)) + (-abs(xe_uniform_float_constants.float_constants[_261].x));
                }
                uint _274 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_274, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(xe_var_loop_address.xxyz);
                if (_274 == 0u)
                {
                    _175 = 3211;
                    _176 = _175;
                    continue;
                }
                uvec4 _288 = xe_var_loop_count;
                uint _290 = _288.x - 1u;
                ivec4 _291 = xe_var_loop_address;
                if (_290 != 0u)
                {
                    uvec4 _295 = _288;
                    _295.x = _290;
                    xe_var_loop_count = _295;
                    ivec4 _302 = _291;
                    _302.x = _291.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _302;
                    _175 = 7087;
                    _176 = _175;
                    continue;
                }
                xe_var_loop_count = uvec4(_288.yzw, 0u);
                xe_var_loop_address = ivec4(_291.yzw, 0);
                uint _315 = bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 0, 8);
                xe_var_loop_count = uvec4(_315, xe_var_loop_count.xyz);
                xe_var_loop_address = ivec4(int(bitfieldExtract(xe_uniform_bool_loop_constants.loop_constants[0].x, 8, 8)), xe_var_loop_address.xyz);
                if (_315 == 0u)
                {
                    _175 = 1163;
                    _176 = _175;
                    continue;
                }
                uvec4 _331 = xe_var_loop_count;
                uint _333 = _331.x - 1u;
                ivec4 _334 = xe_var_loop_address;
                if (_333 != 0u)
                {
                    uvec4 _338 = _331;
                    _338.x = _333;
                    xe_var_loop_count = _338;
                    ivec4 _345 = _334;
                    _345.x = _334.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _345;
                    _175 = 4592;
                    _176 = _175;
                    continue;
                }
                xe_var_loop_count = uvec4(_331.yzw, 0u);
                xe_var_loop_address = ivec4(_334.yzw, 0);
                uvec4 _355 = xe_var_loop_count;
                uint _357 = _355.x - 1u;
                ivec4 _358 = xe_var_loop_address;
                if (_357 != 0u)
                {
                    uvec4 _362 = _355;
                    _362.x = _357;
                    xe_var_loop_count = _362;
                    ivec4 _369 = _358;
                    _369.x = _358.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _369;
                    _175 = 3247;
                    _176 = _175;
                    continue;
                }
                xe_var_loop_count = uvec4(_355.yzw, 0u);
                xe_var_loop_address = ivec4(_358.yzw, 0);
                uvec4 _379 = xe_var_loop_count;
                uint _381 = _379.x - 1u;
                ivec4 _382 = xe_var_loop_address;
                if (_381 != 0u)
                {
                    uvec4 _386 = _379;
                    _386.x = _381;
                    xe_var_loop_count = _386;
                    ivec4 _393 = _382;
                    _393.x = _382.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _393;
                    _175 = 3312;
                    _176 = _175;
                    continue;
                }
                xe_var_loop_count = uvec4(_379.yzw, 0u);
                xe_var_loop_address = ivec4(_382.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _408 = xe_uniform_system_constants.flags & 1024u;
    bool _409 = _408 != 0u;
    float _410 = 1.0 / gl_Position.w;
    float _411 = _409 ? gl_Position.w : _410;
    uint _413 = xe_uniform_system_constants.flags & 256u;
    bool _414 = _413 != 0u;
    vec2 _415 = gl_Position.xy * _411;
    bvec2 _416 = bvec2(_414);
    vec2 _417 = mix(gl_Position.xy, _415, _416);
    uint _420 = xe_uniform_system_constants.flags & 512u;
    bool _421 = _420 != 0u;
    float _422 = gl_Position.z * _411;
    float _423 = _421 ? _422 : gl_Position.z;
    vec3 _424 = vec3(_417, _423);
    vec3 _428 = _424 * xe_uniform_system_constants.ndc_scale;
    vec3 _431 = xe_uniform_system_constants.ndc_offset * _411;
    vec3 _432 = _428 + _431;
    vec4 _433 = vec4(_432, _411);
    gl_Position = _433;
}

