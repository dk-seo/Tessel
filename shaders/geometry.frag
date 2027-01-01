#version 410 core

in vec2 vTexCoord;
in vec3 vNormal;
in vec3 vWorldPos;
in float vViewDepth;

uniform sampler2D uDiffuseMap;
uniform vec3 uAlbedo;
uniform vec3 uSpecular;
uniform float uRoughness;

layout(location = 0) out vec4 gPosition;
layout(location = 1) out vec4 gNormalDepth;
layout(location = 2) out vec4 gDiffuse;
layout(location = 3) out vec4 gSpecular;

void main() {
    vec4 albedo = texture(uDiffuseMap, vTexCoord);
    gPosition = vec4(vWorldPos, 1.0);
    gNormalDepth = vec4(normalize(vNormal), vViewDepth);
    gDiffuse = vec4(albedo.rgb * uAlbedo, 1.0);
    gSpecular = vec4(uSpecular, uRoughness);
}
