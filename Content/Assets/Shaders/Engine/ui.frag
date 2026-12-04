#version 450

// Engine UI: every primitive is evaluated analytically, so edges are anti-aliased
// at any size and DPI without extra geometry. Hot reloadable: tweak the look live.

#include "bindless.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec2 inLocal;
layout(location = 2) flat in vec4 inShape;
layout(location = 3) flat in vec4 inFill;
layout(location = 4) flat in vec4 inBorder;
layout(location = 5) flat in uint inTexture;
layout(location = 6) flat in uint inMode;

layout(location = 0) out vec4 outColor;

layout(push_constant) uniform PushConstants
{
    vec2 screenSize;
    uint samplerIndex;
    uint flags;
} pc;

const uint MODE_BOX    = 0u;
const uint MODE_IMAGE  = 1u;
const uint MODE_TEXT   = 2u;
const uint MODE_SHADOW = 3u;

const uint FLAG_PREMULTIPLIED = 2u;   // UIRenderer: drawing into the UI cache
const uint FLAG_HOLE = 4u;            // UIRenderer: a live image's place in the cache

// Must match UI::Font::kOnEdgeValue.
const float SDF_EDGE = 180.0 / 255.0;

// Signed distance to a rounded box centred at the origin (negative inside).
float RoundedBox(vec2 p, vec2 halfSize, float radius)
{
    radius = min(radius, min(halfSize.x, halfSize.y));
    vec2 q = abs(p) - halfSize + radius;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - radius;
}

vec4 Shade()
{
    if (inMode == MODE_TEXT)
    {
        float dist = SampleTexture(inTexture, pc.samplerIndex, inUV).r;
        // Screen-space smoothing: stays one pixel wide whatever the font size.
        float width = clamp(fwidth(dist) * 0.75, 1.0 / 255.0, 0.25);
        float alpha = smoothstep(SDF_EDGE - width, SDF_EDGE + width, dist);
        return vec4(inFill.rgb, inFill.a * alpha);
    }

    float d = RoundedBox(inLocal, inShape.xy, inShape.z);

    if (inMode == MODE_SHADOW)
    {
        float blur = max(inShape.w, 1.0);
        float a = clamp(0.5 - d / blur, 0.0, 1.0);
        a = a * a * (3.0 - 2.0 * a);
        return vec4(inFill.rgb, inFill.a * a);
    }

    // ~1 pixel anti-aliasing (Local is in pixels).
    float coverage = clamp(0.5 - d, 0.0, 1.0);

    vec4 color = inFill;
    if (inMode == MODE_IMAGE)
    {
        color *= SampleTexture(inTexture, pc.samplerIndex, inUV);
    }

    float borderWidth = inShape.w;
    if (borderWidth > 0.0)
    {
        // 0 inside the inner edge, 1 inside the border band.
        float inner = clamp(d + borderWidth + 0.5, 0.0, 1.0);
        color = mix(color, inBorder, inner);
    }

    return vec4(color.rgb, color.a * coverage);
}

void main()
{
    // Into the UI cache: premultiplied (layers stack correctly in a transparent texture); a live
    // image leaves a hole there (it is drawn under the cached image every frame).
    if ((pc.flags & FLAG_HOLE) != 0u)
    {
        outColor = vec4(0.0);
        return;
    }
    vec4 color = Shade();
    outColor = (pc.flags & FLAG_PREMULTIPLIED) != 0u ? vec4(color.rgb * color.a, color.a) : color;
}
