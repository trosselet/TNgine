#version 450

// HDR scene (+ bloom) -> exposure -> white balance, contrast -> tone mapping -> saturation,
// vignette -> the target (sRGB encoding by the hardware).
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

// Colour table in display (sRGB) values: red across a slice, green down, blue from slice to slice.
vec3 ApplyLut(vec3 color)
{
    vec3 low = color * 12.92, high = 1.055 * pow(color, vec3(1.0 / 2.4)) - 0.055;
    vec3 c = mix(high, low, lessThanEqual(color, vec3(0.0031308)));
    float size = float(textureSize(sampler2D(tngTextures[pc.lut], tngSamplers[pc.samplerIndex]), 0).y);
    float blue = c.b * (size - 1.0);
    float slice = min(floor(blue), size - 2.0);
    vec2 uv = vec2((c.r * (size - 1.0) + 0.5) / (size * size), (c.g * (size - 1.0) + 0.5) / size);
    vec3 a = SampleTexture(pc.lut, pc.samplerIndex, uv + vec2(slice / size, 0.0)).rgb;
    vec3 b = SampleTexture(pc.lut, pc.samplerIndex, uv + vec2((slice + 1.0) / size, 0.0)).rgb;
    return SrgbToLinear(mix(a, b, blue - slice));
}

// Mirror of mesh.glsl's: a count as heat.
vec3 HeatOf(float t)
{
    const vec3 ramp[7] = vec3[7](vec3(0.0, 0.0, 0.0), vec3(0.0, 0.1, 0.6), vec3(0.0, 0.6, 0.8), vec3(0.1, 0.8, 0.1),
        vec3(0.95, 0.85, 0.0), vec3(0.95, 0.1, 0.0), vec3(1.0, 1.0, 1.0));
    float x = clamp(t, 0.0, 1.0) * 6.0;
    int i = min(int(x), 5);
    return mix(ramp[i], ramp[i + 1], x - float(i));
}

void main()
{
    vec3 hdr = SampleTexture(pc.source, pc.samplerIndex, inUV).rgb;
    if (pc.mode == 5u)
    {
        // A probe's capture: the light as it is (its ambient occlusion on it), not clamped.
        if (pc.occlusion != 0u)
            hdr *= SampleTexture(pc.occlusion, pc.samplerIndex, inUV).r;
        outColor = vec4(max(hdr, vec3(0.0)), 1.0);
        return;
    }
    if (pc.mode >= 3u)
    {
        // View modes: what the shaders wrote, as it is (ambient occlusion: its own view only).
        vec3 shown = pc.mode == 3u ? SrgbToLinear(HeatOf(hdr.r / 10.0)) : hdr;
        if (pc.occlusion != 0u)
            shown *= SampleTexture(pc.occlusion, pc.samplerIndex, inUV).r;
        outColor = vec4(clamp(shown, 0.0, 1.0), 1.0);
        return;
    }
    if (pc.sharpen > 0.0)
    {
        // Away from the neighbours' average, but never past them (no halos).
        vec3 a = SampleTexture(pc.source, pc.samplerIndex, inUV + vec2(pc.texelSize.x, 0.0)).rgb;
        vec3 b = SampleTexture(pc.source, pc.samplerIndex, inUV - vec2(pc.texelSize.x, 0.0)).rgb;
        vec3 c = SampleTexture(pc.source, pc.samplerIndex, inUV + vec2(0.0, pc.texelSize.y)).rgb;
        vec3 d = SampleTexture(pc.source, pc.samplerIndex, inUV - vec2(0.0, pc.texelSize.y)).rgb;
        vec3 low = min(hdr, min(min(a, b), min(c, d))), high = max(hdr, max(max(a, b), max(c, d)));
        hdr = clamp(hdr + (hdr - (a + b + c + d) * 0.25) * pc.sharpen, low, high);
    }
    if (pc.occlusion != 0u)
        hdr *= SampleTexture(pc.occlusion, pc.samplerIndex, inUV).r;   // the lit scene, not its bloom
    if (pc.bloom != 0u)
        hdr += SampleTexture(pc.bloom, pc.samplerIndex, inUV).rgb * pc.bloomIntensity;
    float exposure = pc.exposure;
    if (pc.autoExposure != 0u)
        exposure *= SampleTexture(pc.autoExposure, pc.samplerIndex, vec2(0.5)).r;
    hdr = max(hdr * exposure, vec3(0.0));

    // White balance: warm/cold along orange-blue, tint along magenta-green; brightness kept.
    vec3 balance = vec3(1.0 + 0.2 * pc.temperature, 1.0 - 0.2 * pc.tint, 1.0 - 0.2 * pc.temperature);
    vec3 balanced = hdr * balance;
    hdr = balanced * (Luminance(hdr) / max(Luminance(balanced), 1e-5));
    // Contrast around middle grey (in stops: highlights and shadows move apart).
    if (pc.contrast != 1.0)
        hdr = 0.18 * pow(hdr / 0.18 + 1e-6, vec3(pc.contrast));

    vec3 color;
    if (pc.mode == 1u)      color = ToneMapNeutral(hdr);
    else if (pc.mode == 2u) color = ToneMapACES(hdr);
    else                    color = hdr;
    // Saturation (0: black and white), then darker corners.
    color = max(mix(vec3(Luminance(color)), color, pc.saturation), vec3(0.0));
    if (pc.lut != 0u)
        color = mix(color, ApplyLut(clamp(color, 0.0, 1.0)), pc.lutStrength);
    if (pc.vignette > 0.0)
    {
        float d = length((inUV - 0.5) * vec2(1.0, 0.8)) * 1.6;
        color *= 1.0 - pc.vignette * smoothstep(0.35, 1.05, d);
    }
    outColor = vec4(clamp(color, 0.0, 1.0), 1.0);
}
