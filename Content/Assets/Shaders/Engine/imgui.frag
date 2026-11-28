#version 450

#include "bindless.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec4 inColor;

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec2 scale;
    vec2 translate;
    uint textureIndex;
    uint samplerIndex;
    uint flags;
} pc;

void main()
{
    outColor = inColor * SampleTexture(pc.textureIndex, pc.samplerIndex, inUV);
}
