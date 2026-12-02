#version 450

// Trails (TrailComponent): ribbon triangles built on the CPU, read from a bindless buffer by
// vertex index. Drawn in the HDR pass after the solid objects, blended like the particles.

#include "mesh.glsl"

struct TrailVertex
{
    vec4 position;   // xyz world, w: across the ribbon (-1..1)
    vec4 color;      // linear rgb x intensity, a: alpha
    vec4 params;     // x: 1 additive / 0 alpha blended
};

TNG_BUFFER_ARRAY(TrailVertex, tngTrailVertices);

layout(location = 0) out vec4 outColor;
layout(location = 1) out float outAcross;
layout(location = 2) out flat float outAdditive;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    TrailVertex v = tngTrailVertices[pc.objectBuffer].items[gl_VertexIndex];
    outColor = v.color;
    outAcross = v.position.w;
    outAdditive = v.params.x;
    gl_Position = frame.viewProjection * vec4(v.position.xyz, 1.0);
}
