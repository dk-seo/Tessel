#version 410 core

in vec2 vTexCoord;
out vec4 FragColor;

uniform sampler2D uTexture;
uniform vec4 uTint;
uniform int uRows;
uniform int uCols;
uniform int uIndex;

void main() {
    int cols = max(uCols, 1);
    int rows = max(uRows, 1);
    int col = uIndex % cols;
    int row = (uIndex / cols) % rows;

    vec2 cellSize = vec2(1.0 / float(cols), 1.0 / float(rows));
    vec2 uv = vec2(
        (float(col) + vTexCoord.x) * cellSize.x,
        (float(row) + vTexCoord.y) * cellSize.y
    );

    vec4 tex = texture(uTexture, uv) * uTint;
    if (tex.a < 0.05) {
        discard;
    }
    FragColor = tex;
}
