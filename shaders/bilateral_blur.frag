#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uInputMap;
uniform sampler2D uNormalDepthMap;
uniform vec2 uDirection;
uniform vec2 uTexelSize;
uniform int uRadius;

void main() {
    vec4 centerColor = texture(uInputMap, vTexCoord);
    vec4 centerND = texture(uNormalDepthMap, vTexCoord);
    vec3 centerN = centerND.xyz;
    float centerD = centerND.w;

    float sigmaS = max(float(uRadius) * 0.5, 1.0);
    float sigmaD = 1.5;
    float twoSigmaSSq = 2.0 * sigmaS * sigmaS;
    float twoSigmaDSq = 2.0 * sigmaD * sigmaD;

    vec4 sum = vec4(0.0);
    float weightSum = 0.0;

    int radius = clamp(uRadius, 1, 16);
    for (int i = -radius; i <= radius; ++i) {
        vec2 offset = uDirection * uTexelSize * float(i);
        vec2 uv = vTexCoord + offset;

        vec4 sampleColor = texture(uInputMap, uv);
        vec4 sampleND = texture(uNormalDepthMap, uv);

        float spatialW = exp(-float(i * i) / twoSigmaSSq);
        float dDiff = sampleND.w - centerD;
        float depthW = exp(-(dDiff * dDiff) / twoSigmaDSq);
        float normalW = max(dot(centerN, sampleND.xyz), 0.0);

        float w = spatialW * depthW * normalW;
        sum += sampleColor * w;
        weightSum += w;
    }

    FragColor = (weightSum > 0.0) ? (sum / weightSum) : centerColor;
}
