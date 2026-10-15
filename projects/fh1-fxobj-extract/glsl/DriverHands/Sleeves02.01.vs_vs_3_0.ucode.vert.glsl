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
    vec4 xe_var_registers[33];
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
    uint _160 = uint(gl_VertexIndex);
    uint _164 = (_160 != xe_uniform_system_constants.line_loop_closing_index) ? _160 : 0u;
    bool _171 = xe_uniform_system_constants.vertex_index_endian == 2u;
    uint _180;
    if ((xe_uniform_system_constants.vertex_index_endian == 1u) || _171)
    {
        _180 = ((_164 >> 8u) & 16711935u) | ((_164 & 16711935u) << 8u);
    }
    else
    {
        _180 = _164;
    }
    uint _188;
    if (_171 || (xe_uniform_system_constants.vertex_index_endian == 3u))
    {
        _188 = bitfieldInsert(_180 >> 16u, _180, 16, 16);
    }
    else
    {
        _188 = _180;
    }
    xe_var_registers[0].x = float(clamp((_188 + uint(xe_uniform_system_constants.vertex_base_index)) & 16777215u, xe_uniform_system_constants.vertex_index_min, xe_uniform_system_constants.vertex_index_max));
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        if (xe_var_predicate)
        {
            vec2 _220 = abs(xe_uniform_float_constants.float_constants[153].xw);
            vec2 _223 = mix(xe_var_registers[xe_var_loop_address.x + 10].zx, _220, lessThan(_220, xe_var_registers[xe_var_loop_address.x + 10].zx));
            vec4 _225 = xe_var_registers[32];
            float _227 = abs(_225.y);
            float _229 = abs(_225.x);
            float _230 = floor(_227);
            float _295 = isnan(-256.0) ? _230 : (isnan(_230) ? (-256.0) : max(_230, -256.0));
            xe_var_address_register = int(isnan(255.0) ? _295 : (isnan(_295) ? 255.0 : min(_295, 255.0)));
            float _236 = (_227 >= _229) ? _227 : _229;
            xe_var_previous_scalar = _236;
            int _239 = xe_var_loop_address.x + 32;
            vec2 _306 = mix(mix(max(_223, vec2(0.0)), vec2(0.0), isnan(_223)), _223, isnan(vec2(0.0)));
            vec2 _241 = mix(mix(min(_306, vec2(1.0)), vec2(1.0), isnan(_306)), _306, isnan(vec2(1.0)));
            xe_var_registers[_239] = vec4(_241.x, xe_var_registers[_239].y, xe_var_registers[_239].z, _241.y);
            int _246 = xe_var_loop_address.x + 16;
            float _317 = isnan(0.0) ? _236 : (isnan(_236) ? 0.0 : max(_236, 0.0));
            float _248 = isnan(1.0) ? _317 : (isnan(_317) ? 1.0 : min(_317, 1.0));
            vec4 _249 = xe_var_registers[_246];
            _249.x = _248;
            _249.w = _248;
            xe_var_registers[_246] = _249;
            int _254 = xe_var_address_register + 136;
            xe_var_previous_scalar = (-abs(xe_uniform_float_constants.float_constants[_254].z)) + (-abs(xe_uniform_float_constants.float_constants[_254].x));
        }
        break;
    }
    uint _269 = xe_uniform_system_constants.flags & 1024u;
    bool _270 = _269 != 0u;
    float _271 = 1.0 / gl_Position.w;
    float _272 = _270 ? gl_Position.w : _271;
    uint _274 = xe_uniform_system_constants.flags & 256u;
    bool _275 = _274 != 0u;
    vec2 _276 = gl_Position.xy * _272;
    bvec2 _277 = bvec2(_275);
    vec2 _278 = mix(gl_Position.xy, _276, _277);
    uint _281 = xe_uniform_system_constants.flags & 512u;
    bool _282 = _281 != 0u;
    float _283 = gl_Position.z * _272;
    float _284 = _282 ? _283 : gl_Position.z;
    vec3 _285 = vec3(_278, _284);
    vec3 _289 = _285 * xe_uniform_system_constants.ndc_scale;
    vec3 _292 = xe_uniform_system_constants.ndc_offset * _272;
    vec3 _293 = _289 + _292;
    vec4 _294 = vec4(_293, _272);
    gl_Position = _294;
}

