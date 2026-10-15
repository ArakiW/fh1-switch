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
            case 7:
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
                    _112.x = _97.x + bitfieldExtract(int(xe_uniform_bool_loop_constants.loop_constants[0].z), 16, 8);
                    xe_var_loop_address = _112;
                    _88 = 0;
                    _89 = _88;
                    continue;
                }
                xe_var_loop_count = uvec4(_93.yzw, 0u);
                xe_var_loop_address = ivec4(_97.yzw, 0);
                uvec4 _122 = xe_var_loop_count;
                uint _124 = _122.x - 1u;
                ivec4 _125 = xe_var_loop_address;
                bool _126 = _124 != 0u;
                if (_126)
                {
                    uvec4 _129 = _122;
                    _129.x = _124;
                    xe_var_loop_count = _129;
                    int _134 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _135 = bitfieldExtract(_134, 16, 8);
                    int _136 = _125.x + _135;
                    ivec4 _137 = _125;
                    _137.x = _136;
                    xe_var_loop_address = _137;
                    _88 = 1160;
                    _89 = _88;
                    continue;
                }
                uvec4 _142 = uvec4(_122.yzw, 0u);
                xe_var_loop_count = _142;
                ivec4 _146 = ivec4(_125.yzw, 0);
                xe_var_loop_address = _146;
                uvec4 _147 = xe_var_loop_count;
                uint _149 = _147.x - 1u;
                ivec4 _150 = xe_var_loop_address;
                bool _151 = _149 != 0u;
                if (_151)
                {
                    uvec4 _154 = _147;
                    _154.x = _149;
                    xe_var_loop_count = _154;
                    int _158 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _159 = bitfieldExtract(_158, 16, 8);
                    int _160 = _150.x + _159;
                    ivec4 _161 = _150;
                    _161.x = _160;
                    xe_var_loop_address = _161;
                    _88 = 7;
                    _89 = _88;
                    continue;
                }
                uvec4 _166 = uvec4(_147.yzw, 0u);
                xe_var_loop_count = _166;
                ivec4 _170 = ivec4(_150.yzw, 0);
                xe_var_loop_address = _170;
                uvec4 _171 = xe_var_loop_count;
                uint _173 = _171.x - 1u;
                ivec4 _174 = xe_var_loop_address;
                bool _175 = _173 != 0u;
                if (_175)
                {
                    uvec4 _178 = _171;
                    _178.x = _173;
                    xe_var_loop_count = _178;
                    int _182 = int(xe_uniform_bool_loop_constants.loop_constants[2].w);
                    int _183 = bitfieldExtract(_182, 16, 8);
                    int _184 = _174.x + _183;
                    ivec4 _185 = _174;
                    _185.x = _184;
                    xe_var_loop_address = _185;
                    _88 = 7424;
                    _89 = _88;
                    continue;
                }
                uvec4 _190 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _190;
                ivec4 _194 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _194;
                uvec4 _195 = xe_var_loop_count;
                uint _197 = _195.x - 1u;
                ivec4 _198 = xe_var_loop_address;
                bool _199 = _197 != 0u;
                if (_199)
                {
                    uvec4 _202 = _195;
                    _202.x = _197;
                    xe_var_loop_count = _202;
                    int _206 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _207 = bitfieldExtract(_206, 16, 8);
                    int _208 = _198.x + _207;
                    ivec4 _209 = _198;
                    _209.x = _208;
                    xe_var_loop_address = _209;
                    _88 = 252;
                    _89 = _88;
                    continue;
                }
                uvec4 _214 = uvec4(_195.yzw, 0u);
                xe_var_loop_count = _214;
                ivec4 _218 = ivec4(_198.yzw, 0);
                xe_var_loop_address = _218;
                uvec4 _219 = xe_var_loop_count;
                uint _221 = _219.x - 1u;
                ivec4 _222 = xe_var_loop_address;
                bool _223 = _221 != 0u;
                if (_223)
                {
                    uvec4 _226 = _219;
                    _226.x = _221;
                    xe_var_loop_count = _226;
                    int _230 = int(xe_uniform_bool_loop_constants.loop_constants[1].x);
                    int _231 = bitfieldExtract(_230, 16, 8);
                    int _232 = _222.x + _231;
                    ivec4 _233 = _222;
                    _233.x = _232;
                    xe_var_loop_address = _233;
                    _88 = 7936;
                    _89 = _88;
                    continue;
                }
                uvec4 _238 = uvec4(_219.yzw, 0u);
                xe_var_loop_count = _238;
                ivec4 _242 = ivec4(_222.yzw, 0);
                xe_var_loop_address = _242;
                uvec4 _243 = xe_var_loop_count;
                uint _245 = _243.x - 1u;
                ivec4 _246 = xe_var_loop_address;
                bool _247 = _245 != 0u;
                if (_247)
                {
                    uvec4 _250 = _243;
                    _250.x = _245;
                    xe_var_loop_count = _250;
                    int _254 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _255 = bitfieldExtract(_254, 16, 8);
                    int _256 = _246.x + _255;
                    ivec4 _257 = _246;
                    _257.x = _256;
                    xe_var_loop_address = _257;
                    _88 = 11;
                    _89 = _88;
                    continue;
                }
                uvec4 _262 = uvec4(_243.yzw, 0u);
                xe_var_loop_count = _262;
                ivec4 _266 = ivec4(_246.yzw, 0);
                xe_var_loop_address = _266;
                uvec4 _267 = xe_var_loop_count;
                uint _269 = _267.x - 1u;
                ivec4 _270 = xe_var_loop_address;
                bool _271 = _269 != 0u;
                if (_271)
                {
                    uvec4 _274 = _267;
                    _274.x = _269;
                    xe_var_loop_count = _274;
                    int _278 = int(xe_uniform_bool_loop_constants.loop_constants[1].y);
                    int _279 = bitfieldExtract(_278, 16, 8);
                    int _280 = _270.x + _279;
                    ivec4 _281 = _270;
                    _281.x = _280;
                    xe_var_loop_address = _281;
                    _88 = 1291;
                    _89 = _88;
                    continue;
                }
                uvec4 _286 = uvec4(_267.yzw, 0u);
                xe_var_loop_count = _286;
                ivec4 _290 = ivec4(_270.yzw, 0);
                xe_var_loop_address = _290;
                uvec4 _291 = xe_var_loop_count;
                uint _293 = _291.x - 1u;
                ivec4 _294 = xe_var_loop_address;
                bool _295 = _293 != 0u;
                if (_295)
                {
                    uvec4 _298 = _291;
                    _298.x = _293;
                    xe_var_loop_count = _298;
                    int _302 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _303 = bitfieldExtract(_302, 16, 8);
                    int _304 = _294.x + _303;
                    ivec4 _305 = _294;
                    _305.x = _304;
                    xe_var_loop_address = _305;
                    _88 = 2307;
                    _89 = _88;
                    continue;
                }
                uvec4 _310 = uvec4(_291.yzw, 0u);
                xe_var_loop_count = _310;
                ivec4 _314 = ivec4(_294.yzw, 0);
                xe_var_loop_address = _314;
                uvec4 _315 = xe_var_loop_count;
                uint _317 = _315.x - 1u;
                ivec4 _318 = xe_var_loop_address;
                bool _319 = _317 != 0u;
                if (_319)
                {
                    uvec4 _322 = _315;
                    _322.x = _317;
                    xe_var_loop_count = _322;
                    int _326 = int(xe_uniform_bool_loop_constants.loop_constants[1].z);
                    int _327 = bitfieldExtract(_326, 16, 8);
                    int _328 = _318.x + _327;
                    ivec4 _329 = _318;
                    _329.x = _328;
                    xe_var_loop_address = _329;
                    _88 = 2049;
                    _89 = _88;
                    continue;
                }
                uvec4 _334 = uvec4(_315.yzw, 0u);
                xe_var_loop_count = _334;
                ivec4 _338 = ivec4(_318.yzw, 0);
                xe_var_loop_address = _338;
                uvec4 _339 = xe_var_loop_count;
                uint _341 = _339.x - 1u;
                ivec4 _342 = xe_var_loop_address;
                bool _343 = _341 != 0u;
                if (_343)
                {
                    uvec4 _346 = _339;
                    _346.x = _341;
                    xe_var_loop_count = _346;
                    int _350 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _351 = bitfieldExtract(_350, 16, 8);
                    int _352 = _342.x + _351;
                    ivec4 _353 = _342;
                    _353.x = _352;
                    xe_var_loop_address = _353;
                    _88 = 7168;
                    _89 = _88;
                    continue;
                }
                uvec4 _358 = uvec4(_339.yzw, 0u);
                xe_var_loop_count = _358;
                ivec4 _362 = ivec4(_342.yzw, 0);
                xe_var_loop_address = _362;
                uvec4 _363 = xe_var_loop_count;
                uint _365 = _363.x - 1u;
                ivec4 _366 = xe_var_loop_address;
                bool _367 = _365 != 0u;
                if (_367)
                {
                    uvec4 _370 = _363;
                    _370.x = _365;
                    xe_var_loop_count = _370;
                    int _374 = int(xe_uniform_bool_loop_constants.loop_constants[0].z);
                    int _375 = bitfieldExtract(_374, 16, 8);
                    int _376 = _366.x + _375;
                    ivec4 _377 = _366;
                    _377.x = _376;
                    xe_var_loop_address = _377;
                    _88 = 252;
                    _89 = _88;
                    continue;
                }
                uvec4 _381 = uvec4(_363.yzw, 0u);
                xe_var_loop_count = _381;
                ivec4 _385 = ivec4(_366.yzw, 0);
                xe_var_loop_address = _385;
                break;
            }
            case 11:
            {
                uvec4 _122 = xe_var_loop_count;
                uint _124 = _122.x - 1u;
                ivec4 _125 = xe_var_loop_address;
                bool _126 = _124 != 0u;
                if (_126)
                {
                    uvec4 _129 = _122;
                    _129.x = _124;
                    xe_var_loop_count = _129;
                    int _134 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _135 = bitfieldExtract(_134, 16, 8);
                    int _136 = _125.x + _135;
                    ivec4 _137 = _125;
                    _137.x = _136;
                    xe_var_loop_address = _137;
                    _88 = 1160;
                    _89 = _88;
                    continue;
                }
                uvec4 _142 = uvec4(_122.yzw, 0u);
                xe_var_loop_count = _142;
                ivec4 _146 = ivec4(_125.yzw, 0);
                xe_var_loop_address = _146;
                uvec4 _147 = xe_var_loop_count;
                uint _149 = _147.x - 1u;
                ivec4 _150 = xe_var_loop_address;
                bool _151 = _149 != 0u;
                if (_151)
                {
                    uvec4 _154 = _147;
                    _154.x = _149;
                    xe_var_loop_count = _154;
                    int _158 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _159 = bitfieldExtract(_158, 16, 8);
                    int _160 = _150.x + _159;
                    ivec4 _161 = _150;
                    _161.x = _160;
                    xe_var_loop_address = _161;
                    _88 = 7;
                    _89 = _88;
                    continue;
                }
                uvec4 _166 = uvec4(_147.yzw, 0u);
                xe_var_loop_count = _166;
                ivec4 _170 = ivec4(_150.yzw, 0);
                xe_var_loop_address = _170;
                uvec4 _171 = xe_var_loop_count;
                uint _173 = _171.x - 1u;
                ivec4 _174 = xe_var_loop_address;
                bool _175 = _173 != 0u;
                if (_175)
                {
                    uvec4 _178 = _171;
                    _178.x = _173;
                    xe_var_loop_count = _178;
                    int _182 = int(xe_uniform_bool_loop_constants.loop_constants[2].w);
                    int _183 = bitfieldExtract(_182, 16, 8);
                    int _184 = _174.x + _183;
                    ivec4 _185 = _174;
                    _185.x = _184;
                    xe_var_loop_address = _185;
                    _88 = 7424;
                    _89 = _88;
                    continue;
                }
                uvec4 _190 = uvec4(_171.yzw, 0u);
                xe_var_loop_count = _190;
                ivec4 _194 = ivec4(_174.yzw, 0);
                xe_var_loop_address = _194;
                uvec4 _195 = xe_var_loop_count;
                uint _197 = _195.x - 1u;
                ivec4 _198 = xe_var_loop_address;
                bool _199 = _197 != 0u;
                if (_199)
                {
                    uvec4 _202 = _195;
                    _202.x = _197;
                    xe_var_loop_count = _202;
                    int _206 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _207 = bitfieldExtract(_206, 16, 8);
                    int _208 = _198.x + _207;
                    ivec4 _209 = _198;
                    _209.x = _208;
                    xe_var_loop_address = _209;
                    _88 = 252;
                    _89 = _88;
                    continue;
                }
                uvec4 _214 = uvec4(_195.yzw, 0u);
                xe_var_loop_count = _214;
                ivec4 _218 = ivec4(_198.yzw, 0);
                xe_var_loop_address = _218;
                uvec4 _219 = xe_var_loop_count;
                uint _221 = _219.x - 1u;
                ivec4 _222 = xe_var_loop_address;
                bool _223 = _221 != 0u;
                if (_223)
                {
                    uvec4 _226 = _219;
                    _226.x = _221;
                    xe_var_loop_count = _226;
                    int _230 = int(xe_uniform_bool_loop_constants.loop_constants[1].x);
                    int _231 = bitfieldExtract(_230, 16, 8);
                    int _232 = _222.x + _231;
                    ivec4 _233 = _222;
                    _233.x = _232;
                    xe_var_loop_address = _233;
                    _88 = 7936;
                    _89 = _88;
                    continue;
                }
                uvec4 _238 = uvec4(_219.yzw, 0u);
                xe_var_loop_count = _238;
                ivec4 _242 = ivec4(_222.yzw, 0);
                xe_var_loop_address = _242;
                uvec4 _243 = xe_var_loop_count;
                uint _245 = _243.x - 1u;
                ivec4 _246 = xe_var_loop_address;
                bool _247 = _245 != 0u;
                if (_247)
                {
                    uvec4 _250 = _243;
                    _250.x = _245;
                    xe_var_loop_count = _250;
                    int _254 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _255 = bitfieldExtract(_254, 16, 8);
                    int _256 = _246.x + _255;
                    ivec4 _257 = _246;
                    _257.x = _256;
                    xe_var_loop_address = _257;
                    _88 = 11;
                    _89 = _88;
                    continue;
                }
                uvec4 _262 = uvec4(_243.yzw, 0u);
                xe_var_loop_count = _262;
                ivec4 _266 = ivec4(_246.yzw, 0);
                xe_var_loop_address = _266;
                uvec4 _267 = xe_var_loop_count;
                uint _269 = _267.x - 1u;
                ivec4 _270 = xe_var_loop_address;
                bool _271 = _269 != 0u;
                if (_271)
                {
                    uvec4 _274 = _267;
                    _274.x = _269;
                    xe_var_loop_count = _274;
                    int _278 = int(xe_uniform_bool_loop_constants.loop_constants[1].y);
                    int _279 = bitfieldExtract(_278, 16, 8);
                    int _280 = _270.x + _279;
                    ivec4 _281 = _270;
                    _281.x = _280;
                    xe_var_loop_address = _281;
                    _88 = 1291;
                    _89 = _88;
                    continue;
                }
                uvec4 _286 = uvec4(_267.yzw, 0u);
                xe_var_loop_count = _286;
                ivec4 _290 = ivec4(_270.yzw, 0);
                xe_var_loop_address = _290;
                uvec4 _291 = xe_var_loop_count;
                uint _293 = _291.x - 1u;
                ivec4 _294 = xe_var_loop_address;
                bool _295 = _293 != 0u;
                if (_295)
                {
                    uvec4 _298 = _291;
                    _298.x = _293;
                    xe_var_loop_count = _298;
                    int _302 = int(xe_uniform_bool_loop_constants.loop_constants[0].x);
                    int _303 = bitfieldExtract(_302, 16, 8);
                    int _304 = _294.x + _303;
                    ivec4 _305 = _294;
                    _305.x = _304;
                    xe_var_loop_address = _305;
                    _88 = 2307;
                    _89 = _88;
                    continue;
                }
                uvec4 _310 = uvec4(_291.yzw, 0u);
                xe_var_loop_count = _310;
                ivec4 _314 = ivec4(_294.yzw, 0);
                xe_var_loop_address = _314;
                uvec4 _315 = xe_var_loop_count;
                uint _317 = _315.x - 1u;
                ivec4 _318 = xe_var_loop_address;
                bool _319 = _317 != 0u;
                if (_319)
                {
                    uvec4 _322 = _315;
                    _322.x = _317;
                    xe_var_loop_count = _322;
                    int _326 = int(xe_uniform_bool_loop_constants.loop_constants[1].z);
                    int _327 = bitfieldExtract(_326, 16, 8);
                    int _328 = _318.x + _327;
                    ivec4 _329 = _318;
                    _329.x = _328;
                    xe_var_loop_address = _329;
                    _88 = 2049;
                    _89 = _88;
                    continue;
                }
                uvec4 _334 = uvec4(_315.yzw, 0u);
                xe_var_loop_count = _334;
                ivec4 _338 = ivec4(_318.yzw, 0);
                xe_var_loop_address = _338;
                uvec4 _339 = xe_var_loop_count;
                uint _341 = _339.x - 1u;
                ivec4 _342 = xe_var_loop_address;
                bool _343 = _341 != 0u;
                if (_343)
                {
                    uvec4 _346 = _339;
                    _346.x = _341;
                    xe_var_loop_count = _346;
                    int _350 = int(xe_uniform_bool_loop_constants.loop_constants[0].w);
                    int _351 = bitfieldExtract(_350, 16, 8);
                    int _352 = _342.x + _351;
                    ivec4 _353 = _342;
                    _353.x = _352;
                    xe_var_loop_address = _353;
                    _88 = 7168;
                    _89 = _88;
                    continue;
                }
                uvec4 _358 = uvec4(_339.yzw, 0u);
                xe_var_loop_count = _358;
                ivec4 _362 = ivec4(_342.yzw, 0);
                xe_var_loop_address = _362;
                uvec4 _363 = xe_var_loop_count;
                uint _365 = _363.x - 1u;
                ivec4 _366 = xe_var_loop_address;
                bool _367 = _365 != 0u;
                if (_367)
                {
                    uvec4 _370 = _363;
                    _370.x = _365;
                    xe_var_loop_count = _370;
                    int _374 = int(xe_uniform_bool_loop_constants.loop_constants[0].z);
                    int _375 = bitfieldExtract(_374, 16, 8);
                    int _376 = _366.x + _375;
                    ivec4 _377 = _366;
                    _377.x = _376;
                    xe_var_loop_address = _377;
                    _88 = 252;
                    _89 = _88;
                    continue;
                }
                uvec4 _381 = uvec4(_363.yzw, 0u);
                xe_var_loop_count = _381;
                ivec4 _385 = ivec4(_366.yzw, 0);
                xe_var_loop_address = _385;
                break;
            }
        }
        break;
    }
    uint _391 = xe_uniform_system_constants.flags & 1024u;
    bool _392 = _391 != 0u;
    float _393 = 1.0 / gl_Position.w;
    float _394 = _392 ? gl_Position.w : _393;
    uint _397 = xe_uniform_system_constants.flags & 256u;
    bool _398 = _397 != 0u;
    vec2 _399 = gl_Position.xy * _394;
    bvec2 _400 = bvec2(_398);
    vec2 _401 = mix(gl_Position.xy, _399, _400);
    uint _404 = xe_uniform_system_constants.flags & 512u;
    bool _405 = _404 != 0u;
    float _406 = gl_Position.z * _394;
    float _407 = _405 ? _406 : gl_Position.z;
    vec3 _408 = vec3(_401, _407);
    vec3 _413 = _408 * xe_uniform_system_constants.ndc_scale;
    vec3 _417 = xe_uniform_system_constants.ndc_offset * _394;
    vec3 _418 = _413 + _417;
    vec4 _419 = vec4(_418, _394);
    gl_Position = _419;
}

