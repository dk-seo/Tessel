#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uPositionMap;
uniform sampler2D uNormalDepthMap;

uniform float uRangeOfInfluence;
uniform float uScaleFactor;
uniform float uContrast;

const float PI = 3.14159265359;
const int AO_N = 20;

float heavisideStep(float v) {
    return (v < 0.0) ? 0.0 : 1.0;
}

void main() {
    vec4 posSample = texture(uPositionMap, vTexCoord);
    if (posSample.w == 0.0) {
        FragColor = vec4(1.0);
        return;
    }

    vec3 P = posSample.xyz;
    vec4 nd = texture(uNormalDepthMap, vTexCoord);
    vec3 N = normalize(nd.xyz);
    float d = max(nd.w, 0.001);

    ivec2 frag = ivec2(gl_FragCoord.xy);
    float phi = float((30 * (frag.x ^ frag.y)) + (10 * frag.x * frag.y));

    float c = 0.1 * uRangeOfInfluence;
    float cSq = c * c;
    float delta = 0.001;
    float n = float(AO_N);

    float S = 0.0;
    for (int i = 0; i < AO_N; ++i) {
        float alpha = (float(i) + 0.5) / n;
        float h = clamp(alpha * uRangeOfInfluence / d, 0.0005, 0.15);
        float theta = 2.0 * PI * alpha * (7.0 * n / 9.0) + phi;

        vec2 sampleUV = clamp(vTexCoord + h * vec2(cos(theta), sin(theta)), vec2(0.001), vec2(0.999));
        vec4 sPos = texture(uPositionMap, sampleUV);
        if (sPos.w == 0.0) {
            continue;
        }

        vec3 Pi = sPos.xyz;
        float di = texture(uNormalDepthMap, sampleUV).w;
        vec3 omegai = Pi - P;
        float lenSq = max(cSq, dot(omegai, omegai));
        S += (max(dot(N, omegai) - delta * di, 0.0) * heavisideStep(uRangeOfInfluence - length(omegai))) / lenSq;
    }

    S *= (2.0 * PI * c / n);
    float A = clamp(1.0 - uScaleFactor * S, 0.0, 1.0);
    A = pow(A, uContrast);
    FragColor = vec4(A, A, A, 1.0);
}
