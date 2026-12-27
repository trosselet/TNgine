#version 450
#include "frame.glsl"

layout(location = 0) out vec4 outColor;

void main()
{
    outColor = vec4(mix(vec3(1.0, 0.95, 0.82), vec3(1.0, 0.45, 0.20), pc.extra.w), 0.75);
}
