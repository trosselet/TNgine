#version 450

// The finished picture, drawn smaller (SceneRenderSettings::RenderScale), enlarged onto the target:
// bilinear, with a little sharpening that never goes past the neighbours (no halos).

#include "post.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

void main()
{
    vec3 color = SampleTexture(pc.source, pc.samplerIndex, inUV).rgb;
    vec3 a = SampleTexture(pc.source, pc.samplerIndex, inUV + vec2(pc.texelSize.x, 0.0)).rgb;
    vec3 b = SampleTexture(pc.source, pc.samplerIndex, inUV - vec2(pc.texelSize.x, 0.0)).rgb;
    vec3 c = SampleTexture(pc.source, pc.samplerIndex, inUV + vec2(0.0, pc.texelSize.y)).rgb;
    vec3 d = SampleTexture(pc.source, pc.samplerIndex, inUV - vec2(0.0, pc.texelSize.y)).rgb;
    vec3 low = min(color, min(min(a, b), min(c, d))), high = max(color, max(max(a, b), max(c, d)));
    outColor = vec4(clamp(color + (color - (a + b + c + d) * 0.25) * pc.sharpen, low, high), 1.0);
}
