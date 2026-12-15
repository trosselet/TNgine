#version 450

// Automatic exposure: a 1 x 1 target holding the exposure, moving towards what the picture's
// average brightness asks for (from the previous frame's value: pc.bloom).

#include "post.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

void main()
{
    // Average of the logarithm: small bright things (the sun, a lamp) do not darken everything.
    float sum = 0.0, weights = 0.0;
    const ivec2 grid = ivec2(24, 14);
    for (int y = 0; y < grid.y; ++y)
        for (int x = 0; x < grid.x; ++x)
        {
            vec2 uv = (vec2(x, y) + 0.5) / vec2(grid);
            float luminance = Luminance(SampleTexture(pc.source, pc.samplerIndex, uv).rgb);
            if (isnan(luminance) || isinf(luminance))
                continue;
            vec2 c = uv - 0.5;
            float weight = exp(-dot(c, c) * 4.0);   // the middle counts more
            sum += log2(clamp(luminance, 1e-3, 1e3)) * weight;
            weights += weight;
        }
    float average = exp2(sum / max(weights, 1e-4));
    float wanted = clamp(0.2 / average, pc.threshold, max(pc.bloomIntensity, pc.threshold));
    if (pc.mode == 0u)   // (mode 1: no previous value, start right there)
    {
        float previous = max(SampleTexture(pc.bloom, pc.samplerIndex, vec2(0.5)).r, 1e-4);
        wanted = exp2(mix(log2(previous), log2(wanted), pc.exposure));
    }
    outColor = vec4(wanted, 0.0, 0.0, 1.0);
}
