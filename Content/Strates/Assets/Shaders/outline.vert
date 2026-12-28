#version 450
#include "frame.glsl"

// One edge of the block aimed at (App/VoxelRenderer.cpp), a little nearer to the eye than the block.
void main()
{
    vec3 position = pc.origin.xyz + (gl_VertexIndex % 2 == 0 ? vec3(0.0) : pc.extra.xyz);
    gl_Position = frame.viewProjection * vec4(position * 0.997, 1.0);
}
