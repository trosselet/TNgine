#version 450

// HDR scene (+ bloom) -> exposure -> tone mapping -> the target (sRGB encoding by the hardware).
// Hot reloadable: try other curves while the game runs.

#include "post.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

// Khronos PBR Neutral: colours are kept as authored up to ~0.8, highlights roll off to white.
vec3 ToneMapNeutral(vec3 color)
{
    const float startCompression = 0.8 - 0.04;
    const float desaturation = 0.15;

    float x = min(color.r, min(color.g, color.b));
    float offset = x < 0.08 ? x - 6.25 * x * x : 0.04;
    color -= offset;

    float peak = max(color.r, max(color.g, color.b));
    if (peak < startCompression)
        return color;

    const float d = 1.0 - startCompression;
    float newPeak = 1.0 - d * d / (peak + d - startCompression);
    color *= newPeak / peak;

    float g = 1.0 - 1.0 / (desaturation * (peak - newPeak) + 1.0);
    return mix(color, vec3(newPeak), g);
}

// ACES filmic curve, Narkowicz fit.
vec3 ToneMapACES(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec3 hdr = SampleTexture(pc.source, pc.samplerIndex, inUV).rgb;
    if (pc.bloom != 0u)
        hdr += SampleTexture(pc.bloom, pc.samplerIndex, inUV).rgb * pc.bloomIntensity;
    hdr = max(hdr * pc.exposure, vec3(0.0));

    vec3 color;
    if (pc.mode == 1u)      color = ToneMapNeutral(hdr);
    else if (pc.mode == 2u) color = ToneMapACES(hdr);
    else                    color = hdr;
    outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
