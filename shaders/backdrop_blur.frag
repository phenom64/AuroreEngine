/*
 * This Source Code Form is subject to the terms of the Mozilla Public
 * License, v. 2.0. If a copy of the MPL was not distributed with this
 * file, You can obtain one at https://mozilla.org/MPL/2.0/.
 */
#version 450
// Backdrop blur, one texel per fragment (texelFetch, clamp-to-edge):
//   mode 0 copy, 1 separable Gaussian (axis, radius; sigma = max(1, r/2)),
//   2 2x2 box downsample, 3 bilinear upsample to params.zw.
layout(push_constant) uniform Params { ivec4 params; ivec4 mode; } pc;
layout(set = 0, binding = 0) uniform sampler2D src;
layout(location = 0) out vec4 out_color;

vec4 load(ivec2 p, ivec2 size) { return texelFetch(src, clamp(p, ivec2(0), size - ivec2(1)), 0); }

void main() {
    const ivec2 size = textureSize(src, 0);
    const ivec2 gid = ivec2(gl_FragCoord.xy);
    if(pc.mode.x == 0) {
        out_color = texelFetch(src, gid, 0);
    } else if(pc.mode.x == 1) {
        const int radius = pc.params.y;
        const float sigma = max(1.0, float(max(radius, 0)) * 0.5);
        const float two_sigma2 = 2.0 * sigma * sigma;
        const ivec2 axis = pc.params.x == 0 ? ivec2(1, 0) : ivec2(0, 1);
        vec4 acc = vec4(0.0);
        float wsum = 0.0;
        for(int d = -radius; d <= radius; ++d) {
            const float w = exp(-float(d * d) / two_sigma2);
            acc += w * load(gid + axis * d, size);
            wsum += w;
        }
        out_color = acc / max(wsum, 1e-6);
    } else if(pc.mode.x == 2) {
        const ivec2 s = gid * 2;
        out_color = 0.25 * (load(s, size) + load(s + ivec2(1, 0), size) +
                            load(s + ivec2(0, 1), size) + load(s + ivec2(1, 1), size));
    } else {
        const vec2 uv = (vec2(gid) + vec2(0.5)) * (vec2(size) / vec2(pc.params.zw)) - vec2(0.5);
        const ivec2 p = ivec2(floor(uv));
        const vec2 f = fract(uv);
        const vec4 cx0 = mix(load(p, size), load(p + ivec2(1, 0), size), f.x);
        const vec4 cx1 = mix(load(p + ivec2(0, 1), size), load(p + ivec2(1, 1), size), f.x);
        out_color = mix(cx0, cx1, f.y);
    }
}
