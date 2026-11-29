#version 450

// Bloom upsample: 3x3 tent filter of the smaller level, added to the current one (additive blend).

#include "post.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

vec3 Fetch(vec2 offset)
{
    return SampleTexture(pc.source, pc.samplerIndex, inUV + offset * pc.texelSize).rgb;
}

void main()
{
    vec3 color = Fetch(vec2(0.0, 0.0)) * 4.0;
    color += (Fetch(vec2(-1.0, 0.0)) + Fetch(vec2(1.0, 0.0)) + Fetch(vec2(0.0, -1.0)) + Fetch(vec2(0.0, 1.0))) * 2.0;
    color += Fetch(vec2(-1.0, -1.0)) + Fetch(vec2(1.0, -1.0)) + Fetch(vec2(-1.0, 1.0)) + Fetch(vec2(1.0, 1.0));
    outColor = vec4(color / 16.0, 1.0);
}
