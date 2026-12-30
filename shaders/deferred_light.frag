#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uPositionMap;
uniform sampler2D uNormalDepthMap;
uniform sampler2D uDiffuseMap;
uniform sampler2D uSpecularMap;
uniform sampler2D uShadowMap;

uniform int uLightType; // 0 = directional, 1 = point
uniform vec3 uLightPos;
uniform vec3 uLightDir;
uniform vec4 uLightColor;
uniform float uLightRadius;
uniform vec3 uEyePos;

uniform int uUseShadows;
uniform mat4 uLightView;
uniform mat4 uLightProjection;
uniform float uShadowNear;
uniform float uShadowFar;
uniform float uESMExponent;

const float PI = 3.14159265359;

float computeESMShadow(vec3 worldPos) {
    vec4 lightViewPos = uLightView * vec4(worldPos, 1.0);
    vec4 clipPos = uLightProjection * lightViewPos;
    vec3 ndc = clipPos.xyz / max(clipPos.w, 0.0001);
    vec2 uv = ndc.xy * 0.5 + 0.5;

    if (uv.x < 0.0 || uv.x > 1.0 || uv.y < 0.0 || uv.y > 1.0 || ndc.z > 1.0 || ndc.z < -1.0) {
        return 1.0;
    }

    float receiverDepth = clamp((-lightViewPos.z - uShadowNear) / max(uShadowFar - uShadowNear, 0.001), 0.0, 1.0);
    float occluderExp = texture(uShadowMap, uv).r;
    float receiverExp = exp(-uESMExponent * receiverDepth);
    return clamp(occluderExp * receiverExp, 0.0, 1.0);
}

void main() {
    vec4 posSample = texture(uPositionMap, vTexCoord);
    if (posSample.w == 0.0) {
        discard;
    }

    vec3 P = posSample.xyz;
    vec3 N = normalize(texture(uNormalDepthMap, vTexCoord).xyz);
    vec3 V = normalize(uEyePos - P);
    vec3 albedo = pow(max(texture(uDiffuseMap, vTexCoord).rgb, vec3(0.0)), vec3(2.2));
    vec4 specRough = texture(uSpecularMap, vTexCoord);
    vec3 specColor = pow(max(specRough.rgb, vec3(0.0)), vec3(2.2));
    float roughness = clamp(specRough.w, 1.0, 512.0);

    vec3 L = vec3(0.0);
    float attenuation = 1.0;
    float shadow = 1.0;

    if (uLightType == 0) {
        L = normalize(-uLightDir);
        if (uUseShadows != 0) {
            shadow = computeESMShadow(P);
        }
    } else {
        vec3 toLight = uLightPos - P;
        float dist = length(toLight);
        if (dist >= uLightRadius || dist < 0.0001) {
            discard;
        }
        L = toLight / dist;
        float x = clamp(dist / uLightRadius, 0.0, 1.0);
        attenuation = (1.0 - x * x);
        attenuation *= attenuation;
    }

    float ndl = max(dot(N, L), 0.0);
    if (ndl <= 0.0) {
        discard;
    }

    vec3 H = normalize(L + V);
    float ndh = max(dot(N, H), 0.0);

    vec3 lightLin = pow(max(uLightColor.rgb, vec3(0.0)), vec3(2.2)) * uLightColor.a;
    vec3 diffuse = (albedo / PI) * ndl;
    float specNorm = (roughness + 2.0) / (8.0 * PI);
    vec3 fresnel = specColor + (vec3(1.0) - specColor) * pow(1.0 - max(dot(L, H), 0.0), 5.0);
    vec3 specular = fresnel * specNorm * pow(ndh, roughness) * ndl;

    vec3 result = (diffuse + specular) * lightLin * attenuation * shadow;
    FragColor = vec4(result, 1.0);
}
