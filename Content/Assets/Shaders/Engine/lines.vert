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
    // Drawn after the temporal anti-aliasing, so without its jitter; a little nearer in depth only, as
    // the surfaces they lie on moved by a fraction of a pixel.
    gl_Position = frame.steadyViewProjection * vec4(v.position.xyz, 1.0);
    vec4 nearer = frame.steadyViewProjection * vec4(mix(v.position.xyz, frame.cameraPosition.xyz, 0.002), 1.0);
    if (nearer.w > 1e-4)
        gl_Position.z = nearer.z / nearer.w * gl_Position.w;
}
