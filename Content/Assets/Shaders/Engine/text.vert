#version 450

// World text (TextRenderComponent): glyph quads laid out on the CPU, read from a bindless buffer
// by vertex index. Drawn in the HDR pass after the solid objects, unlit.

#include "mesh.glsl"

struct TextVertex
{
    vec4 position;   // xyz world
    vec4 uv;         // xy atlas
    vec4 color;      // linear rgb x intensity, a: alpha
};

TNG_BUFFER_ARRAY(TextVertex, tngTextVertices);

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outUV;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    TextVertex v = tngTextVertices[pc.objectBuffer].items[gl_VertexIndex];
    outColor = v.color;
    outUV = v.uv.xy;
    gl_Position = frame.viewProjection * vec4(v.position.xyz, 1.0);
}
