#version 460

const vec4 positions[3] = vec4[](
    vec4( 0.0, +1.0, 0.0, 1.0),
    vec4(-1.0, -1.0, 0.0, 1.0),
    vec4(+1.0, -1.0, 0.0, 1.0)
);

// RGB color per vertex (red top, green bottom-left, blue bottom-right)
const vec4 colors[3] = vec4[](
    vec4(1.0, 0.0, 0.0, 1.0),
    vec4(0.0, 1.0, 0.0, 1.0),
    vec4(0.0, 0.0, 1.0, 1.0)
);

layout(location = 0) out vec4 vColor;

void main() {
    gl_Position = positions[gl_VertexID];
    vColor = colors[gl_VertexID];
}