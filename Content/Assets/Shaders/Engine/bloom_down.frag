#version 450

// Bloom downsample: 13-tap filter (Jimenez, "Next Generation Post Processing in Call of Duty:
// Advanced Warfare"). The first pass also keeps only the bright part (soft threshold) and
// weights each group by 1 / (1 + luminance) so single very bright pixels do not flicker.

#include "post.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

vec3 Fetch(vec2 offset)
{
    // HDR sources may hold huge values (or inf from a bad shader): keep them finite.
    return min(SampleTexture(pc.source, pc.samplerIndex, inUV + offset * pc.texelSize).rgb, vec3(65000.0));
}

float KarisWeight(vec3 c)
{
    return 1.0 / (1.0 + Luminance(c));
}

void main()
{
    vec3 a = Fetch(vec2(-2.0, -2.0)), b = Fetch(vec2(0.0, -2.0)), c = Fetch(vec2(2.0, -2.0));
    vec3 d = Fetch(vec2(-2.0,  0.0)), e = Fetch(vec2(0.0,  0.0)), f = Fetch(vec2(2.0,  0.0));
    vec3 g = Fetch(vec2(-2.0,  2.0)), h = Fetch(vec2(0.0,  2.0)), i = Fetch(vec2(2.0,  2.0));
    vec3 j = Fetch(vec2(-1.0, -1.0)), k = Fetch(vec2(1.0, -1.0));
    vec3 l = Fetch(vec2(-1.0,  1.0)), m = Fetch(vec2(1.0,  1.0));

    vec3 color;
    if (pc.mode == 1u)
    {
        vec3 g0 = (a + b + d + e) * 0.25;
        vec3 g1 = (b + c + e + f) * 0.25;
        vec3 g2 = (d + e + g + h) * 0.25;
        vec3 g3 = (e + f + h + i) * 0.25;
        vec3 g4 = (j + k + l + m) * 0.25;
        float w0 = KarisWeight(g0) * 0.125, w1 = KarisWeight(g1) * 0.125, w2 = KarisWeight(g2) * 0.125;
        float w3 = KarisWeight(g3) * 0.125, w4 = KarisWeight(g4) * 0.5;
        color = (g0 * w0 + g1 * w1 + g2 * w2 + g3 * w3 + g4 * w4) / (w0 + w1 + w2 + w3 + w4);

        // Soft knee: a smooth ramp from threshold - knee to threshold + knee.
        float brightness = max(color.r, max(color.g, color.b));
        float knee = max(pc.threshold * 0.5, 1e-4);
        float soft = clamp(brightness - pc.threshold + knee, 0.0, 2.0 * knee);
        soft = soft * soft / (4.0 * knee);
        color *= max(soft, brightness - pc.threshold) / max(brightness, 1e-4);
    }
    else
    {
        color = e * 0.125 + (a + c + g + i) * 0.03125 + (b + d + f + h) * 0.0625 + (j + k + l + m) * 0.125;
    }
    outColor = vec4(color, 1.0);
}
