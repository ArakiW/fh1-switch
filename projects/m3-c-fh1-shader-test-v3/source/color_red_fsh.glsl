#version 460

layout (location = 0) out vec4 outColor;

void main() {
    // Solid red — the vertex shader (Bentley_paint.00.vs_vs_3_0, real FH1
    // Xenos VS) does not output any varyings, so this fragment shader
    // ignores inputs entirely.
    outColor = vec4(1.0, 0.0, 0.0, 1.0);
}