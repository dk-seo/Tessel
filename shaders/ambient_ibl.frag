#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uPositionMap;
uniform sampler2D uNormalDepthMap;
uniform sampler2D uDiffuseMap;
uniform sampler2D uSpecularMap;
uniform sampler2D uSkyMap;
uniform sampler2D uIrradianceMap;
uniform sampler2D uSSAOMap;

uniform vec4 uAmbient;
uniform vec3 uEyePos;
uniform float uSkyDimension;
uniform int uUseIBL;
uniform int uUseSSAO;

const float PI = 3.14159265359;
const float TWO_PI = 6.28318530718;

float radicalInverseVdC(uint bits) {
    bits = (bits << 16u) | (bits >> 16u);
    bits = ((bits & 0x55555555u) << 1u) | ((bits & 0xAAAAAAAAu) >> 1u);
    bits = ((bits & 0x33333333u) << 2u) | ((bits & 0xCCCCCCCCu) >> 2u);
    bits = ((bits & 0x0F0F0F0Fu) << 4u) | ((bits & 0xF0F0F0F0u) >> 4u);
    bits = ((bits & 0x00FF00FFu) << 8u) | ((bits & 0xFF00FF00u) >> 8u);
    return float(bits) * 2.3283064365386963e-10;
}

vec2 dirToEquirectUV(vec3 d) {
    d = normalize(d);
    return vec2(0.5 - atan(d.z, d.x) / TWO_PI, acos(clamp(d.y, -1.0, 1.0)) / PI);
}

void main() {
    vec4 posSample = texture(uPositionMap, vTexCoord);
    if (posSample.w == 0.0) {
        discard;
    }

    vec3 albedo = pow(max(texture(uDiffuseMap, vTexCoord).rgb, vec3(0.0)), vec3(2.2));
    vec4 specRough = texture(uSpecularMap, vTexCoord);
    vec3 specColor = pow(max(specRough.rgb, vec3(0.0)), vec3(2.2));
    float roughness = max(specRough.w, 1.0);

    vec3 P = posSample.xyz;
    vec3 N = normalize(texture(uNormalDepthMap, vTexCoord).xyz);
    vec3 V = normalize(uEyePos - P);
    float ao = (uUseSSAO != 0) ? texture(uSSAOMap, vTexCoord).r : 1.0;

    vec3 ambLin = pow(max(uAmbient.rgb, vec3(0.0)), vec3(2.2));

    if (uUseIBL == 0) {
        // Hemisphere ambient for crisp 3D readability without external HDR IBL maps
        float hemi = N.y * 0.5 + 0.5;
        vec3 groundTint = vec3(0.18, 0.16, 0.22);
        vec3 skyTint = vec3(0.85, 0.92, 1.15);
        vec3 hemiColor = mix(groundTint, skyTint, hemi);
        vec3 simpleAmb = ambLin * hemiColor * albedo * 0.75 * ao;
        FragColor = vec4(simpleAmb, 1.0);
        return;
    }

    // Diffuse IBL from equirectangular irradiance map
    vec2 irrUV = dirToEquirectUV(N);
    vec3 irradiance = textureLod(uIrradianceMap, irrUV, 0.0).rgb;
    vec3 diffuse = ambLin * (albedo / PI) * irradiance;

    // Specular IBL importance sampling (Hammersley sequence)
    vec3 R = reflect(-V, N);
    vec3 up = abs(R.z) < 0.999 ? vec3(0.0, 0.0, 1.0) : vec3(1.0, 0.0, 0.0);
    vec3 A = normalize(cross(up, R));
    vec3 B = normalize(cross(R, A));

    vec3 specular = vec3(0.0);
    const int N_SAMPLES = 4;
    for (int i = 0; i < N_SAMPLES; ++i) {
        vec2 xi = vec2(float(i) / float(N_SAMPLES), radicalInverseVdC(uint(i)));
        float theta = acos(pow(clamp(xi.y, 0.0001, 1.0), 1.0 / (roughness + 1.0)));
        float phi = TWO_PI * (0.5 - xi.x);

        vec3 rl = vec3(cos(phi) * sin(theta), cos(theta), sin(phi) * sin(theta));
        vec3 L = normalize(rl.x * A + rl.z * B + rl.y * R);
        vec3 H = normalize(L + V);

        float ndh = max(dot(N, H), 0.0);
        float distribution = max(((roughness + 2.0) / TWO_PI) * pow(ndh, roughness), 0.0001);
        vec3 fresnel = specColor + (vec3(1.0) - specColor) * pow(1.0 - max(dot(L, H), 0.0), 5.0);

        float level = max(0.5 * log2(max(uSkyDimension, 1.0) / float(N_SAMPLES)) - 0.5 * log2(distribution), 0.0);
        vec2 luv = dirToEquirectUV(L);
        specular += ambLin * (fresnel * 0.25) * max(dot(N, L), 0.0) * textureLod(uSkyMap, luv, level).rgb;
    }
    specular /= float(N_SAMPLES);

    FragColor = vec4(ao * (diffuse + specular), 1.0);
}
