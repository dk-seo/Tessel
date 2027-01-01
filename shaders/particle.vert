#version 410 core

layout(location = 0) in vec3 aPosition;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aTexCoord;

uniform mat4 uView;
uniform mat4 uProjection;
uniform vec3 uCenter;
uniform float uSize;
uniform vec3 uCameraRight;
uniform vec3 uCameraUp;

out vec2 vTexCoord;
out float vViewDepth;

void main() {
    vec3 worldPos = uCenter + (uCameraRight * aPosition.x + uCameraUp * aPosition.y) * uSize;
    vec4 viewPos = uView * vec4(worldPos, 1.0);
    vTexCoord = aTexCoord;
    vViewDepth = -viewPos.z;
    gl_Position = uProjection * viewPos;
}
