#version 450

// Debug lines (SceneRenderer::DrawLine / DrawBox / DrawGrid): no vertex buffer,
// vertices are read from a bindless storage buffer with gl_VertexIndex.

#include "mesh.glsl"

struct LineVertex
{
    vec4 position;   // xyz world, w unused
    vec4 color;      // sRGB + alpha
};

TNG_BUFFER_ARRAY(LineVertex, tngLines);

layout(location = 0) out vec4 outColor;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    LineVertex v = tngLines[pc.objectBuffer].items[gl_VertexIndex];   // objectBuffer = line buffer here

    outColor = vec4(SrgbToLinear(v.color.rgb), v.color.a);
    gl_Position = frame.viewProjection * vec4(v.position.xyz, 1.0);
}
