#version 410 core

in float vLightDepth;
out vec4 FragColor;

uniform float uNear;
uniform float uFar;
uniform float uExponent;

void main() {
    float normalizedDepth = clamp((vLightDepth - uNear) / max(uFar - uNear, 0.001), 0.0, 1.0);
    float esm = exp(uExponent * normalizedDepth);
    FragColor = vec4(esm, 0.0, 0.0, 1.0);
}
