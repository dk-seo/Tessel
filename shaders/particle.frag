#version 410 core

in vec2 vTexCoord;
in float vViewDepth;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform sampler2D uGPosition;
uniform sampler2D uGNormalDepth;
uniform vec2 uScreenSize;
uniform vec4 uColor;

void main() {
    vec2 screenUV = gl_FragCoord.xy / max(uScreenSize, vec2(1.0));
    vec4 gPos = texture(uGPosition, screenUV);
    if (gPos.w > 0.5 && vViewDepth > texture(uGNormalDepth, screenUV).w) {
        discard;
    }
    vec4 tex = texture(uTexture, vTexCoord);
    FragColor = vec4(tex.rgb * uColor.rgb, tex.a * uColor.a);
}
