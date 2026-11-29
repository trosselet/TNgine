#version 450

// FXAA (after Timothy Lottes' FXAA 3.11, quality version): finds edges from luma contrast,
// walks along them to find their ends, and blends across the edge in proportion to where the
// pixel sits on it. Runs on the tone-mapped image; luma is taken in a perceptual (gamma) space.

#include "post.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

const float EDGE_THRESHOLD_MIN = 0.0312;
const float EDGE_THRESHOLD_MAX = 0.125;
const float SUBPIXEL_QUALITY = 0.75;
const int ITERATIONS = 12;
const float STEPS[ITERATIONS] = float[](1.0, 1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 2.0, 2.0, 4.0, 8.0);

vec3 Fetch(vec2 uv)
{
    return SampleTexture(pc.source, pc.samplerIndex, uv).rgb;
}

float Luma(vec2 uv)
{
    return sqrt(Luminance(Fetch(uv)));   // the source is linear (sRGB texture): back to ~gamma
}

void main()
{
    vec2 uv = inUV;
    vec2 t = pc.texelSize;
    vec3 colorM = Fetch(uv);

    float lM = sqrt(Luminance(colorM));
    float lN = Luma(uv + vec2(0.0, -t.y));
    float lS = Luma(uv + vec2(0.0, t.y));
    float lE = Luma(uv + vec2(t.x, 0.0));
    float lW = Luma(uv + vec2(-t.x, 0.0));

    float lMax = max(lM, max(max(lN, lS), max(lE, lW)));
    float lMin = min(lM, min(min(lN, lS), min(lE, lW)));
    float range = lMax - lMin;
    if (range < max(EDGE_THRESHOLD_MIN, lMax * EDGE_THRESHOLD_MAX))
    {
        outColor = vec4(colorM, 1.0);   // flat area: nothing to do
        return;
    }

    float lNW = Luma(uv + vec2(-t.x, -t.y));
    float lNE = Luma(uv + vec2(t.x, -t.y));
    float lSW = Luma(uv + vec2(-t.x, t.y));
    float lSE = Luma(uv + vec2(t.x, t.y));

    // Horizontal or vertical edge?
    float edgeH = abs(-2.0 * lW + lNW + lSW) + abs(-2.0 * lM + lN + lS) * 2.0 + abs(-2.0 * lE + lNE + lSE);
    float edgeV = abs(-2.0 * lN + lNW + lNE) + abs(-2.0 * lM + lW + lE) * 2.0 + abs(-2.0 * lS + lSW + lSE);
    bool horizontal = edgeH >= edgeV;

    // Which side of the pixel the edge is on.
    float l1 = horizontal ? lN : lW;
    float l2 = horizontal ? lS : lE;
    float gradient1 = l1 - lM;
    float gradient2 = l2 - lM;
    bool steeper1 = abs(gradient1) >= abs(gradient2);
    float gradientScaled = 0.25 * max(abs(gradient1), abs(gradient2));

    float stepLength = horizontal ? t.y : t.x;
    float lLocal;
    if (steeper1)
    {
        stepLength = -stepLength;
        lLocal = 0.5 * (l1 + lM);
    }
    else
    {
        lLocal = 0.5 * (l2 + lM);
    }

    // Walk both ways along the edge until its ends.
    vec2 current = uv;
    if (horizontal) current.y += stepLength * 0.5;
    else current.x += stepLength * 0.5;

    vec2 offset = horizontal ? vec2(t.x, 0.0) : vec2(0.0, t.y);
    vec2 uv1 = current - offset;
    vec2 uv2 = current + offset;
    float end1 = Luma(uv1) - lLocal;
    float end2 = Luma(uv2) - lLocal;
    bool reached1 = abs(end1) >= gradientScaled;
    bool reached2 = abs(end2) >= gradientScaled;

    for (int i = 0; i < ITERATIONS && !(reached1 && reached2); ++i)
    {
        if (!reached1)
        {
            uv1 -= offset * STEPS[i];
            end1 = Luma(uv1) - lLocal;
            reached1 = abs(end1) >= gradientScaled;
        }
        if (!reached2)
        {
            uv2 += offset * STEPS[i];
            end2 = Luma(uv2) - lLocal;
            reached2 = abs(end2) >= gradientScaled;
        }
    }

    float distance1 = horizontal ? uv.x - uv1.x : uv.y - uv1.y;
    float distance2 = horizontal ? uv2.x - uv.x : uv2.y - uv.y;
    bool nearer1 = distance1 < distance2;
    float distanceFinal = min(distance1, distance2);
    float edgeLength = distance1 + distance2;
    float pixelOffset = -distanceFinal / edgeLength + 0.5;

    // Only blend when the nearer end agrees with the side the pixel is on.
    bool lumaMSmaller = lM < lLocal;
    bool correctVariation = ((nearer1 ? end1 : end2) < 0.0) != lumaMSmaller;
    float finalOffset = correctVariation ? pixelOffset : 0.0;

    // Sub-pixel aliasing (thin features): blend by local contrast.
    float lAverage = (1.0 / 12.0) * (2.0 * (lN + lS + lE + lW) + lNW + lNE + lSW + lSE);
    float subPixel1 = clamp(abs(lAverage - lM) / range, 0.0, 1.0);
    float subPixel2 = (-2.0 * subPixel1 + 3.0) * subPixel1 * subPixel1;
    finalOffset = max(finalOffset, subPixel2 * subPixel2 * SUBPIXEL_QUALITY);

    vec2 finalUV = uv;
    if (horizontal) finalUV.y += finalOffset * stepLength;
    else finalUV.x += finalOffset * stepLength;
    outColor = vec4(Fetch(finalUV), 1.0);
}
