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
const uint MODE_ICON   = 4u;

// Must match UI::Icon.
const uint ICON_CHEVRON_RIGHT = 1u;
const uint ICON_CHEVRON_DOWN  = 2u;
const uint ICON_CHEVRON_LEFT  = 3u;
const uint ICON_CHEVRON_UP    = 4u;
const uint ICON_CARET_RIGHT   = 5u;
const uint ICON_CARET_DOWN    = 6u;
const uint ICON_CLOSE         = 7u;
const uint ICON_CHECK         = 8u;
const uint ICON_PLUS          = 9u;
const uint ICON_MINUS         = 10u;
const uint ICON_SEARCH        = 11u;
const uint ICON_DOT           = 12u;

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

float Segment(vec2 p, vec2 a, vec2 b)
{
    vec2 pa = p - a, ba = b - a;
    float h = clamp(dot(pa, ba) / dot(ba, ba), 0.0, 1.0);
    return length(pa - ba * h);
}

// Signed distance to a triangle (negative inside).
float Triangle(vec2 p, vec2 p0, vec2 p1, vec2 p2)
{
    vec2 e0 = p1 - p0, e1 = p2 - p1, e2 = p0 - p2;
    vec2 v0 = p - p0, v1 = p - p1, v2 = p - p2;
    vec2 pq0 = v0 - e0 * clamp(dot(v0, e0) / dot(e0, e0), 0.0, 1.0);
    vec2 pq1 = v1 - e1 * clamp(dot(v1, e1) / dot(e1, e1), 0.0, 1.0);
    vec2 pq2 = v2 - e2 * clamp(dot(v2, e2) / dot(e2, e2), 0.0, 1.0);
    float s = sign(e0.x * e2.y - e0.y * e2.x);
    vec2 d = min(min(vec2(dot(pq0, pq0), s * (v0.x * e0.y - v0.y * e0.x)),
                     vec2(dot(pq1, pq1), s * (v1.x * e1.y - v1.y * e1.x))),
                     vec2(dot(pq2, pq2), s * (v2.x * e2.y - v2.y * e2.x)));
    return -sqrt(d.x) * sign(d.y);
}

// Icons live in [-1, 1] (y down); strokes are round-capped. Returns pixels.
float IconDistance(uint icon, vec2 local, float halfSize, float strokePixels)
{
    vec2 p = local / halfSize;
    float r = strokePixels * 0.5 / halfSize;   // half stroke, icon units
    float d = 1e3;
    if (icon == ICON_CHEVRON_RIGHT)      d = min(Segment(p, vec2(-0.22, -0.5), vec2(0.28, 0.0)), Segment(p, vec2(0.28, 0.0), vec2(-0.22, 0.5))) - r;
    else if (icon == ICON_CHEVRON_LEFT)  d = min(Segment(p, vec2(0.22, -0.5), vec2(-0.28, 0.0)), Segment(p, vec2(-0.28, 0.0), vec2(0.22, 0.5))) - r;
    else if (icon == ICON_CHEVRON_DOWN)  d = min(Segment(p, vec2(-0.5, -0.22), vec2(0.0, 0.28)), Segment(p, vec2(0.0, 0.28), vec2(0.5, -0.22))) - r;
    else if (icon == ICON_CHEVRON_UP)    d = min(Segment(p, vec2(-0.5, 0.22), vec2(0.0, -0.28)), Segment(p, vec2(0.0, -0.28), vec2(0.5, 0.22))) - r;
    else if (icon == ICON_CARET_RIGHT)   d = Triangle(p, vec2(-0.3, -0.55), vec2(0.42, 0.0), vec2(-0.3, 0.55)) - 0.04;
    else if (icon == ICON_CARET_DOWN)    d = Triangle(p, vec2(-0.55, -0.3), vec2(0.55, -0.3), vec2(0.0, 0.42)) - 0.04;
    else if (icon == ICON_CLOSE)         d = min(Segment(p, vec2(-0.5, -0.5), vec2(0.5, 0.5)), Segment(p, vec2(-0.5, 0.5), vec2(0.5, -0.5))) - r;
    else if (icon == ICON_CHECK)         d = min(Segment(p, vec2(-0.55, 0.02), vec2(-0.15, 0.42)), Segment(p, vec2(-0.15, 0.42), vec2(0.58, -0.4))) - r;
    else if (icon == ICON_PLUS)          d = min(Segment(p, vec2(-0.6, 0.0), vec2(0.6, 0.0)), Segment(p, vec2(0.0, -0.6), vec2(0.0, 0.6))) - r;
    else if (icon == ICON_MINUS)         d = Segment(p, vec2(-0.6, 0.0), vec2(0.6, 0.0)) - r;
    else if (icon == ICON_SEARCH)        d = min(abs(length(p - vec2(-0.14, -0.14)) - 0.42), Segment(p, vec2(0.18, 0.18), vec2(0.6, 0.6))) - r;
    else if (icon == ICON_DOT)           d = length(p) - 0.32;
    return d * halfSize;
}

vec4 Shade()
{
    if (inMode == MODE_ICON)
    {
        float d = IconDistance(inTexture, inLocal, inShape.x, inShape.w);
        return vec4(inFill.rgb, inFill.a * clamp(0.5 - d, 0.0, 1.0));
    }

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
