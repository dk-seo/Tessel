#version 410 core

in vec2 vTexCoord;
in vec3 vNormal;
in vec3 vWorldPos;
in float vViewDepth;

uniform vec3 uColor;
uniform vec3 uLightDir;

out vec4 FragColor;

void main() {
    vec3 N = normalize(vNormal);
    vec3 L = normalize(-uLightDir);
    float diff = max(dot(N, L), 0.0);
    vec3 lit = uColor * (0.25 + 0.75 * diff);
    FragColor = vec4(lit, 1.0);
}
