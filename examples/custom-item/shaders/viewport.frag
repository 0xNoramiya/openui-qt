#version 440
// SPDX-License-Identifier: MIT
layout(location = 0) in vec2 uv;
layout(location = 0) out vec4 fragColor;

layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float zoom;
    float brightness;
    float contrast;
    vec2 fit;
};
layout(binding = 1) uniform sampler2D image;

void main() {
    // Item coordinates to image coordinates: centred, aspect kept, zoomed about the centre.
    vec2 p = (uv - 0.5) / (fit * zoom) + 0.5;
    vec3 rgb = vec3(0.08);
    if (p.x >= 0.0 && p.y >= 0.0 && p.x <= 1.0 && p.y <= 1.0) {
        vec3 c = texture(image, p).rgb;
        rgb = clamp((c - 0.5) * contrast + 0.5 + brightness, 0.0, 1.0);
    }
    fragColor = vec4(rgb, 1.0) * qt_Opacity;
}
