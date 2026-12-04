#version 450

// The cached engine UI (premultiplied) over the frame: one full-screen triangle.

#include "bindless.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform CompositeConstants
{
    uint source;
    uint samplerIndex;
} pc;

void main()
{
    outColor = SampleTexture(pc.source, pc.samplerIndex, inUV);
}
