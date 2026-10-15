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
    int _88;
    int _89 = 0;
    SPIRV_CROSS_LOOP
    for (;;)
    {
        SPIRV_CROSS_BRANCH
        switch (_89)
        {
            case 0:
            {
            }
            case 2:
            {
                uvec4 _93 = xe_var_loop_count;
                uint _96 = _93.x - 1u;
                ivec4 _97 = xe_var_loop_address;
                if (_96 != 0u)
                {
                    uvec4 _101 = _93;
                    _101.x = _96;
                    xe_var_loop_count = _101;
                    ivec4 _112 = _97;
                    _112.x = _97.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].w), 16, 8);
                    xe_var_loop_address = _112;
                    _88 = 2;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_93.yzw, 0u);
                xe_var_loop_address = ivec4(_97.yzw, 0);
                uvec4 _122 = xe_var_loop_count;
                uint _124 = _122.x - 1u;
                ivec4 _125 = xe_var_loop_address;
                if (_124 != 0u)
                {
                    uvec4 _129 = _122;
                    _129.x = _124;
                    xe_var_loop_count = _129;
                    ivec4 _136 = _125;
                    _136.x = _125.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].z), 16, 8);
                    xe_var_loop_address = _136;
                    _88 = 644;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_122.yzw, 0u);
                xe_var_loop_address = ivec4(_125.yzw, 0);
                uvec4 _146 = xe_var_loop_count;
                uint _148 = _146.x - 1u;
                ivec4 _149 = xe_var_loop_address;
                if (_148 != 0u)
                {
                    uvec4 _153 = _146;
                    _153.x = _148;
                    xe_var_loop_count = _153;
                    ivec4 _160 = _149;
                    _160.x = _149.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].w), 16, 8);
                    xe_var_loop_address = _160;
                    _88 = 2056;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_146.yzw, 0u);
                xe_var_loop_address = ivec4(_149.yzw, 0);
                uvec4 _170 = xe_var_loop_count;
                uint _172 = _170.x - 1u;
                ivec4 _173 = xe_var_loop_address;
                if (_172 != 0u)
                {
                    uvec4 _177 = _170;
                    _177.x = _172;
                    xe_var_loop_count = _177;
                    ivec4 _184 = _173;
                    _184.x = _173.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].y), 16, 8);
                    xe_var_loop_address = _184;
                    _88 = 7936;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_170.yzw, 0u);
                xe_var_loop_address = ivec4(_173.yzw, 0);
                uvec4 _194 = xe_var_loop_count;
                uint _196 = _194.x - 1u;
                ivec4 _197 = xe_var_loop_address;
                if (_196 != 0u)
                {
                    uvec4 _201 = _194;
                    _201.x = _196;
                    xe_var_loop_count = _201;
                    ivec4 _208 = _197;
                    _208.x = _197.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].z), 16, 8);
                    xe_var_loop_address = _208;
                    _88 = 1536;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_194.yzw, 0u);
                xe_var_loop_address = ivec4(_197.yzw, 0);
                uvec4 _218 = xe_var_loop_count;
                uint _220 = _218.x - 1u;
                ivec4 _221 = xe_var_loop_address;
                if (_220 != 0u)
                {
                    uvec4 _225 = _218;
                    _225.x = _220;
                    xe_var_loop_count = _225;
                    ivec4 _232 = _221;
                    _232.x = _221.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[2].x), 16, 8);
                    xe_var_loop_address = _232;
                    _88 = 761;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_218.yzw, 0u);
                xe_var_loop_address = ivec4(_221.yzw, 0);
                uvec4 _242 = xe_var_loop_count;
                uint _244 = _242.x - 1u;
                ivec4 _245 = xe_var_loop_address;
                if (_244 != 0u)
                {
                    uvec4 _249 = _242;
                    _249.x = _244;
                    xe_var_loop_count = _249;
                    ivec4 _256 = _245;
                    _256.x = _245.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].w), 16, 8);
                    xe_var_loop_address = _256;
                    _88 = 779;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_242.yzw, 0u);
                xe_var_loop_address = ivec4(_245.yzw, 0);
                uvec4 _266 = xe_var_loop_count;
                uint _268 = _266.x - 1u;
                ivec4 _269 = xe_var_loop_address;
                if (_268 != 0u)
                {
                    uvec4 _273 = _266;
                    _273.x = _268;
                    xe_var_loop_count = _273;
                    ivec4 _280 = _269;
                    _280.x = _269.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].x), 16, 8);
                    xe_var_loop_address = _280;
                    _88 = 768;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_266.yzw, 0u);
                xe_var_loop_address = ivec4(_269.yzw, 0);
                uvec4 _290 = xe_var_loop_count;
                uint _292 = _290.x - 1u;
                ivec4 _293 = xe_var_loop_address;
                if (_292 != 0u)
                {
                    uvec4 _297 = _290;
                    _297.x = _292;
                    xe_var_loop_count = _297;
                    ivec4 _304 = _293;
                    _304.x = _293.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _304;
                    _88 = 7687;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_290.yzw, 0u);
                xe_var_loop_address = ivec4(_293.yzw, 0);
                uvec4 _314 = xe_var_loop_count;
                uint _316 = _314.x - 1u;
                ivec4 _317 = xe_var_loop_address;
                if (_316 != 0u)
                {
                    uvec4 _321 = _314;
                    _321.x = _316;
                    xe_var_loop_count = _321;
                    ivec4 _328 = _317;
                    _328.x = _317.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].y), 16, 8);
                    xe_var_loop_address = _328;
                    _88 = 768;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_314.yzw, 0u);
                xe_var_loop_address = ivec4(_317.yzw, 0);
                uvec4 _337 = xe_var_loop_count;
                uint _339 = _337.x - 1u;
                ivec4 _340 = xe_var_loop_address;
                if (_339 != 0u)
                {
                    uvec4 _344 = _337;
                    _344.x = _339;
                    xe_var_loop_count = _344;
                    ivec4 _351 = _340;
                    _351.x = _340.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[1].x), 16, 8);
                    xe_var_loop_address = _351;
                    _88 = 6912;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_337.yzw, 0u);
                xe_var_loop_address = ivec4(_340.yzw, 0);
                break;
            }
        }
        break;
    }
    uint _366 = xe_uniform_system_constants.flags & 1024u;
    bool _367 = _366 != 0u;
    float _368 = 1.0 / gl_Position.w;
    float _369 = _367 ? gl_Position.w : _368;
    uint _372 = xe_uniform_system_constants.flags & 256u;
    bool _373 = _372 != 0u;
    vec2 _374 = gl_Position.xy * _369;
    bvec2 _375 = bvec2(_373);
    vec2 _376 = mix(gl_Position.xy, _374, _375);
    uint _379 = xe_uniform_system_constants.flags & 512u;
    bool _380 = _379 != 0u;
    float _381 = gl_Position.z * _369;
    float _382 = _380 ? _381 : gl_Position.z;
    vec3 _383 = vec3(_376, _382);
    vec3 _388 = _383 * xe_uniform_system_constants.ndc_scale;
    vec3 _392 = xe_uniform_system_constants.ndc_offset * _369;
    vec3 _393 = _388 + _392;
    vec4 _394 = vec4(_393, _369);
    gl_Position = _394;
}

