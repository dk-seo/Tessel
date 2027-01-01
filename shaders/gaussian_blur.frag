#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uInputMap;
uniform vec2 uDirection;
uniform vec2 uTexelSize;
uniform int uRadius;

void main() {
    float sigma = max(float(uRadius) * 0.5, 1.0);
    float twoSigmaSq = 2.0 * sigma * sigma;

    vec4 sum = vec4(0.0);
    float weightSum = 0.0;

    int radius = clamp(uRadius, 1, 16);
    for (int i = -radius; i <= radius; ++i) {
        vec2 offset = uDirection * uTexelSize * float(i);
        vec2 uv = vTexCoord + offset;
        float w = exp(-float(i * i) / twoSigmaSq);
        sum += texture(uInputMap, uv) * w;
        weightSum += w;
    }

    FragColor = (weightSum > 0.0) ? (sum / weightSum) : texture(uInputMap, vTexCoord);
}
