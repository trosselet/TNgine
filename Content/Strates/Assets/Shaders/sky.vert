#version 450
#include "frame.glsl"

// One triangle over the whole screen, at the very back.
layout(location = 0) out vec3 outDirection;

void main()
{
    vec2 corner = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
    vec4 far = frame.inverseViewProjection * vec4(corner, 1.0, 1.0);
    outDirection = far.xyz / far.w;
    gl_Position = vec4(corner, 1.0, 1.0);
}
