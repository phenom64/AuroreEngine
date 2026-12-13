/* SPDX-License-Identifier: MPL-2.0 */
#version 450
layout(location=0) out vec2 texCoord;
layout(location=1) out vec4 vertexColor;
layout(push_constant) uniform TriangleParams {
    layout(offset=0) vec4 positions[3];
    layout(offset=48) vec4 colors[3];
    // uvs[0..1] then uvs[2]: the C++ vec2[3] bytes, in a layout std140
    // (GLES uniform blocks) can express too.
    layout(offset=96) vec4 uv01;
    layout(offset=112) vec2 uv2;
    layout(offset=120) uint index;
    layout(offset=124) uint encoding;
} params;
void main() {
    vec4 position=params.positions[gl_VertexIndex];
    gl_Position=vec4((position.xy*2.0-1.0)*position.w,
                     position.z*position.w,position.w);
    texCoord=gl_VertexIndex==0?params.uv01.xy:gl_VertexIndex==1?params.uv01.zw:params.uv2;
    vertexColor=params.colors[gl_VertexIndex];
}
