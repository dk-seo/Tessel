#version 410 core

out vec2 vTexCoord;

void main() {
    // Fullscreen triangle covering NDC [-1, 1]^2 without a vertex buffer
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vTexCoord = pos;
    gl_Position = vec4(pos * 2.0 - 1.0, 0.0, 1.0);
}
