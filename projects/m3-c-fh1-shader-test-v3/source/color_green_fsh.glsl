#version 460

layout (location = 0) out vec4 outColor;

void main() {
    // Solid green — second draw call's fragment shader (paired with the same
    // FH1 Xenos vertex shader as the red one, just different mesh + colour).
    outColor = vec4(0.0, 1.0, 0.1, 1.0);
}