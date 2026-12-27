#version 450
#include "frame.glsl"

// The edges of the block aimed at, and a second frame inside its faces that closes in as it breaks.
void main()
{
    const int ends[24] = int[](0, 1, 1, 3, 3, 2, 2, 0, 4, 5, 5, 7, 7, 6, 6, 4, 0, 4, 1, 5, 2, 6, 3, 7);
    int corner = ends[gl_VertexIndex % 24];
    vec3 unit = vec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
    float grow = gl_VertexIndex < 24 ? 0.004 : 0.004 + 0.05 * pc.extra.w;
    vec3 position = pc.origin.xyz + unit * pc.extra.xyz + (unit * 2.0 - 1.0) * grow;
    gl_Position = frame.viewProjection * vec4(position, 1.0);
}
