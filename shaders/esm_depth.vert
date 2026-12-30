#version 410 core

layout(location = 0) in vec3 aPosition;

uniform mat4 uModel;
uniform mat4 uLightView;
uniform mat4 uLightProjection;

out float vLightDepth;

void main() {
    vec4 lightViewPos = uLightView * uModel * vec4(aPosition, 1.0);
    vLightDepth = -lightViewPos.z;
    gl_Position = uLightProjection * lightViewPos;
}
