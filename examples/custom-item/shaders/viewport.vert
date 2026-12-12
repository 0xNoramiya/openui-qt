#version 440
// SPDX-License-Identifier: MIT
layout(location = 0) in vec4 vertex;
layout(location = 1) in vec2 texCoord;
layout(location = 0) out vec2 uv;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float zoom;
    float brightness;
    float contrast;
    vec2 fit;  // the part of the item the image covers at zoom 1, per axis
};

void main() {
    uv = texCoord;
    gl_Position = qt_Matrix * vertex;
}
