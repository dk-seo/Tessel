#version 410 core

out vec2 vTexCoord;
out vec3 vRayDir;

uniform mat4 uInvProjection;
uniform mat4 uInvView;

void main() {
    vec2 pos = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);
    vTexCoord = pos;
    vec2 ndc = pos * 2.0 - 1.0;
    vec4 viewDir = uInvProjection * vec4(ndc, -1.0, 1.0);
    viewDir = vec4(viewDir.xy, -1.0, 0.0);
    vRayDir = (uInvView * viewDir).xyz;
    gl_Position = vec4(ndc, 0.9999, 1.0);
}
