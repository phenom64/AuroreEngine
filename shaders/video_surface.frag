/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#version 450
// Planar YUV -> encoded RGB, one texel per fragment. The output is stored
// UNORM and sampled through an sRGB view, like an RGBA upload.
layout(set = 0, binding = 0) uniform sampler2D inputY;
layout(set = 0, binding = 1) uniform sampler2D inputU; // RG = UV for NV12
layout(set = 0, binding = 2) uniform sampler2D inputV;
layout(push_constant) uniform Conversion {
    float kr;
    float kb;
    float yOffset;
    float yScale;
    float chromaScale;
    uint nv12;
} c;
layout(location = 0) out vec4 out_color;

void main() {
    const ivec2 p = ivec2(gl_FragCoord.xy);
    const vec2 uv = texelFetch(inputU, p / 2, 0).rg * 255.0;
    const float y = (texelFetch(inputY, p, 0).r * 255.0 - c.yOffset) * c.yScale;
    const float u = (uv.r - 128.0) * c.chromaScale;
    const float v = ((c.nv12 != 0u ? uv.g : texelFetch(inputV, p / 2, 0).r * 255.0) - 128.0) * c.chromaScale;
    const float kg = 1.0 - c.kr - c.kb;
    const vec3 rgb = vec3(y + 2.0 * (1.0 - c.kr) * v,
                          y - 2.0 * c.kb * (1.0 - c.kb) / kg * u - 2.0 * c.kr * (1.0 - c.kr) / kg * v,
                          y + 2.0 * (1.0 - c.kb) * u);
    out_color = vec4(clamp(rgb, 0.0, 1.0), 1.0);
}
