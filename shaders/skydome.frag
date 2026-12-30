#version 410 core

in vec2 vTexCoord;
in vec3 vRayDir;
out vec4 FragColor;

uniform sampler2D uPositionMap;
uniform sampler2D uSkyMap;
uniform float uExposure;
uniform int uUseSkyMap;

const float PI = 3.14159265359;
const float TWO_PI = 6.28318530718;

void main() {
    vec4 posSample = texture(uPositionMap, vTexCoord);
    if (posSample.w > 0.0) {
        discard;
    }

    vec3 d = normalize(vRayDir);
    if (uUseSkyMap != 0) {
        vec2 uv = vec2(0.5 - atan(d.z, d.x) / TWO_PI, acos(clamp(d.y, -1.0, 1.0)) / PI);
        vec3 hdr = texture(uSkyMap, uv).rgb * uExposure;
        FragColor = vec4(hdr, 1.0);
        return;
    }

    // Procedural twilight/space gradient fallback (linear radiance; final blit tone-maps)
    vec3 nadir = vec3(0.015, 0.018, 0.035);
    vec3 horizon = vec3(0.09, 0.14, 0.28);
    vec3 zenith = vec3(0.02, 0.03, 0.09);
    vec3 sky = (d.y >= 0.0)
        ? mix(horizon, zenith, pow(clamp(d.y, 0.0, 1.0), 0.55))
        : mix(horizon, nadir, pow(clamp(-d.y, 0.0, 1.0), 0.7));

    // Subtle glowing horizon band
    float band = exp(-abs(d.y) * 14.0) * 0.18;
    sky += vec3(0.25, 0.40, 0.85) * band;
    FragColor = vec4(sky, 1.0);
}
