#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uSceneMap;
uniform sampler2D uPositionMap;
uniform sampler2D uNormalDepthMap;
uniform sampler2D uDiffuseMap;
uniform sampler2D uSpecularMap;
uniform sampler2D uShadowMap;
uniform sampler2D uBlurredShadowMap;
uniform sampler2D uSSAOMap;

uniform int uMode; // 0=final tone-mapped, 1=G-Buffer 2x2, 2=raw ESM shadow, 3=blurred ESM shadow, 4=SSAO
uniform float uESMExponent;

vec3 toneMapAndGamma(vec3 hdr) {
    vec3 mapped = hdr / (hdr + vec3(1.0));
    return pow(max(mapped, vec3(0.0)), vec3(1.0 / 2.2));
}

void main() {
    if (uMode == 0) {
        vec3 scene = texture(uSceneMap, vTexCoord).rgb;
        FragColor = vec4(toneMapAndGamma(scene), 1.0);
        return;
    }

    if (uMode == 1) {
        // 2x2 G-Buffer split: TL=Position, TR=Normal, BL=Diffuse, BR=Specular
        vec2 uv = fract(vTexCoord * 2.0);
        if (vTexCoord.x < 0.5 && vTexCoord.y >= 0.5) {
            vec3 p = texture(uPositionMap, uv).xyz;
            FragColor = vec4(abs(p) * 0.05, 1.0);
        } else if (vTexCoord.x >= 0.5 && vTexCoord.y >= 0.5) {
            vec3 n = texture(uNormalDepthMap, uv).xyz;
            FragColor = vec4(n * 0.5 + 0.5, 1.0);
        } else if (vTexCoord.x < 0.5 && vTexCoord.y < 0.5) {
            FragColor = vec4(texture(uDiffuseMap, uv).rgb, 1.0);
        } else {
            FragColor = vec4(texture(uSpecularMap, uv).rgb, 1.0);
        }
        return;
    }

    if (uMode == 2) {
        float esm = max(texture(uShadowMap, vTexCoord).r, 1.0);
        float d = clamp(log(esm) / max(uESMExponent, 0.001), 0.0, 1.0);
        FragColor = vec4(vec3(d), 1.0);
        return;
    }

    if (uMode == 3) {
        float esm = max(texture(uBlurredShadowMap, vTexCoord).r, 1.0);
        float d = clamp(log(esm) / max(uESMExponent, 0.001), 0.0, 1.0);
        FragColor = vec4(vec3(d), 1.0);
        return;
    }

    float ao = texture(uSSAOMap, vTexCoord).r;
    FragColor = vec4(vec3(ao), 1.0);
}
