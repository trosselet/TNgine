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
const uint ICON_SAVE = 13u;
const uint ICON_UNDO = 14u;
const uint ICON_REDO = 15u;
const uint ICON_PLAY = 16u;
const uint ICON_PAUSE = 17u;
const uint ICON_STOP = 18u;
const uint ICON_STEP = 19u;
const uint ICON_MOVE = 20u;
const uint ICON_ROTATE = 21u;
const uint ICON_SCALE = 22u;
const uint ICON_GLOBE = 23u;
const uint ICON_AXES = 24u;
const uint ICON_GEAR = 25u;
const uint ICON_FOLDER = 26u;
const uint ICON_FILE = 27u;
const uint ICON_EYE = 28u;
const uint ICON_EYE_OFF = 29u;
const uint ICON_CUBE = 30u;
const uint ICON_BULB = 31u;
const uint ICON_SUN = 32u;
const uint ICON_CAMERA = 33u;
const uint ICON_PERSON = 34u;
const uint ICON_CODE = 35u;
const uint ICON_SPEAKER = 36u;
const uint ICON_SPARKLES = 37u;
const uint ICON_GRID = 38u;
const uint ICON_MAGNET = 39u;
const uint ICON_FILTER = 40u;
const uint ICON_MORE = 41u;
const uint ICON_MOUNTAIN = 42u;
const uint ICON_WAVE = 43u;
const uint ICON_PICTURE = 44u;
const uint ICON_SPHERE = 45u;
const uint ICON_FILM = 46u;
const uint ICON_LETTER = 47u;
const uint ICON_TARGET = 48u;
const uint ICON_MAXIMIZE = 49u;
const uint ICON_REFRESH = 50u;
const uint ICON_TRASH = 51u;
const uint ICON_MENU = 52u;
const uint ICON_LINK = 53u;
const uint ICON_HAMMER = 54u;
const uint ICON_TERMINAL = 55u;
const uint ICON_GAMEPAD = 56u;
const uint ICON_CHART = 57u;
const uint ICON_CURSOR = 58u;
const uint ICON_CURVE = 59u;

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

// Part of a ring: where the direction to its middle turns less than acos(limit) from `towards`
// (limit 0: a half, towards 1: less). Its ends are cut square.
float Arc(vec2 p, float radius, vec2 towards, float limit)
{
    float d = abs(length(p) - radius);
    return dot(normalize(p + 1e-5), towards) >= limit ? d : 1e2;
}

float ArrowEnds(vec2 p)
{
    vec2 q = abs(p);
    if (q.y > q.x) q = q.yx;   // the four ends are one
    return Segment(q, vec2(0.76, 0.0), vec2(0.54, 0.22));
}

float Rays(vec2 p, float from, float to, float count)
{
    float turn = 6.2831853 / count;
    float a = mod(atan(p.y, p.x) + turn * 0.5, turn) - turn * 0.5;
    return Segment(length(p) * vec2(cos(a), sin(a)), vec2(from, 0.0), vec2(to, 0.0));
}

float Gear(vec2 p, float r)
{
    float teeth = Rays(p, 0.50, 0.70, 8.0) - 0.13;
    return max(min(length(p) - 0.54, teeth), 0.24 - length(p));
}

float Lens(vec2 p)   // an eye's outline
{
    float top = abs(length(p - vec2(0.0, 0.42)) - 0.90), bottom = abs(length(p - vec2(0.0, -0.42)) - 0.90);
    return min(p.y <= 0.0 && abs(p.x) <= 0.80 ? top : 1e2, p.y >= 0.0 && abs(p.x) <= 0.80 ? bottom : 1e2);
}

float Star(vec2 p, float size)   // four points
{
    vec2 q = abs(p) / size;
    return (pow(q.x + 1e-4, 0.55) + pow(q.y + 1e-4, 0.55) - 1.0) * size * 0.5;
}

float Turned(vec2 p, vec2 halfSize)   // a box at 45 degrees
{
    return RoundedBox(vec2(p.x + p.y, p.y - p.x) * 0.70710678, halfSize, 0.05);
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
    else if (icon == ICON_SAVE) d = min(min(abs(RoundedBox(p, vec2(0.66), 0.12)), abs(RoundedBox(p - vec2(0.0, 0.36), vec2(0.36, 0.30), 0.04))), abs(RoundedBox(p - vec2(0.0, -0.46), vec2(0.28, 0.20), 0.04))) - r;
    else if (icon == ICON_UNDO) d = min(min(min(Segment(p, vec2(-0.62, -0.22), vec2(0.2, -0.22)), Arc(p - vec2(0.2, 0.17), 0.39, vec2(1.0, 0.0), 0.0)), Segment(p, vec2(0.2, 0.56), vec2(-0.28, 0.56))), min(Segment(p, vec2(-0.62, -0.22), vec2(-0.28, -0.56)), Segment(p, vec2(-0.62, -0.22), vec2(-0.28, 0.12)))) - r;
    else if (icon == ICON_REDO) d = min(min(min(Segment(p, vec2(0.62, -0.22), vec2(-0.2, -0.22)), Arc(p - vec2(-0.2, 0.17), 0.39, vec2(-1.0, 0.0), 0.0)), Segment(p, vec2(-0.2, 0.56), vec2(0.28, 0.56))), min(Segment(p, vec2(0.62, -0.22), vec2(0.28, -0.56)), Segment(p, vec2(0.62, -0.22), vec2(0.28, 0.12)))) - r;
    else if (icon == ICON_PLAY) d = Triangle(p, vec2(-0.42, -0.62), vec2(0.62, 0.0), vec2(-0.42, 0.62)) - 0.08;
    else if (icon == ICON_PAUSE) d = min(RoundedBox(p - vec2(-0.32, 0.0), vec2(0.17, 0.62), 0.06), RoundedBox(p - vec2(0.32, 0.0), vec2(0.17, 0.62), 0.06));
    else if (icon == ICON_STOP) d = RoundedBox(p, vec2(0.56), 0.10);
    else if (icon == ICON_STEP) d = min(Triangle(p, vec2(-0.56, -0.56), vec2(0.26, 0.0), vec2(-0.56, 0.56)) - 0.06, RoundedBox(p - vec2(0.50, 0.0), vec2(0.12, 0.62), 0.04));
    else if (icon == ICON_MOVE) d = min(min(Segment(p, vec2(-0.76, 0.0), vec2(0.76, 0.0)), Segment(p, vec2(0.0, -0.76), vec2(0.0, 0.76))), ArrowEnds(p)) - r;
    else if (icon == ICON_ROTATE) d = min(min(length(p) - 0.08, Arc(p, 0.62, vec2(-0.6, 0.8), -0.82)), min(Segment(p, vec2(0.62, -0.62), vec2(0.60, -0.16)), Segment(p, vec2(0.12, -0.20), vec2(0.60, -0.16)))) - r;
    else if (icon == ICON_SCALE) d = min(min(abs(RoundedBox(p - vec2(-0.38, 0.38), vec2(0.30), 0.04)), Segment(p, vec2(-0.02, 0.02), vec2(0.66, -0.66))), min(Segment(p, vec2(0.66, -0.66), vec2(0.18, -0.66)), Segment(p, vec2(0.66, -0.66), vec2(0.66, -0.18)))) - r;
    else if (icon == ICON_GLOBE) d = min(min(abs(length(p) - 0.70), Segment(p, vec2(-0.70, 0.0), vec2(0.70, 0.0))), abs(length(p * vec2(2.2, 1.0)) - 0.70) / 1.6) - r;
    else if (icon == ICON_AXES) d = min(min(Segment(p, vec2(-0.30, 0.30), vec2(-0.30, -0.70)), Segment(p, vec2(-0.30, 0.30), vec2(0.70, 0.30))), Segment(p, vec2(-0.30, 0.30), vec2(-0.72, 0.70))) - r * 1.2;
    else if (icon == ICON_GEAR) d = Gear(p, r);
    else if (icon == ICON_FOLDER) d = min(RoundedBox(p - vec2(0.0, 0.12), vec2(0.78, 0.50), 0.10), RoundedBox(p - vec2(-0.36, -0.40), vec2(0.40, 0.22), 0.10));
    else if (icon == ICON_FILE) d = min(min(Segment(p, vec2(-0.50, -0.72), vec2(0.14, -0.72)), Segment(p, vec2(0.14, -0.72), vec2(0.50, -0.34))), min(min(Segment(p, vec2(0.50, -0.34), vec2(0.50, 0.72)), Segment(p, vec2(0.50, 0.72), vec2(-0.50, 0.72))), min(Segment(p, vec2(-0.50, 0.72), vec2(-0.50, -0.72)), min(Segment(p, vec2(0.14, -0.72), vec2(0.14, -0.34)), Segment(p, vec2(0.14, -0.34), vec2(0.50, -0.34)))))) - r;
    else if (icon == ICON_EYE) d = min(Lens(p) - r, length(p) - 0.22);
    else if (icon == ICON_EYE_OFF) d = min(Lens(p), Segment(p, vec2(-0.62, 0.62), vec2(0.62, -0.62))) - r;
    else if (icon == ICON_CUBE) d = min(min(min(Segment(p, vec2(0.0, -0.76), vec2(0.66, -0.38)), Segment(p, vec2(0.66, -0.38), vec2(0.66, 0.38))), min(Segment(p, vec2(0.66, 0.38), vec2(0.0, 0.76)), Segment(p, vec2(0.0, 0.76), vec2(-0.66, 0.38)))), min(min(Segment(p, vec2(-0.66, 0.38), vec2(-0.66, -0.38)), Segment(p, vec2(-0.66, -0.38), vec2(0.0, -0.76))), min(min(Segment(p, vec2(0.0, 0.0), vec2(-0.66, -0.38)), Segment(p, vec2(0.0, 0.0), vec2(0.66, -0.38))), Segment(p, vec2(0.0, 0.0), vec2(0.0, 0.76))))) - r;
    else if (icon == ICON_BULB) d = min(abs(length(p - vec2(0.0, -0.22)) - 0.48), min(Segment(p, vec2(-0.20, 0.42), vec2(0.20, 0.42)), Segment(p, vec2(-0.14, 0.70), vec2(0.14, 0.70)))) - r;
    else if (icon == ICON_SUN) d = min(abs(length(p) - 0.32) - r, Rays(p, 0.54, 0.78, 8.0) - r);
    else if (icon == ICON_CAMERA) d = min(abs(RoundedBox(p - vec2(-0.18, 0.0), vec2(0.54, 0.42), 0.10)) - r, Triangle(p, vec2(0.74, -0.36), vec2(0.74, 0.36), vec2(0.38, 0.0)) - 0.04);
    else if (icon == ICON_PERSON) d = min(length(p - vec2(0.0, -0.42)) - 0.27, max(RoundedBox(p - vec2(0.0, 0.62), vec2(0.52, 0.58), 0.50), p.y - 0.74));
    else if (icon == ICON_CODE) d = min(min(min(Segment(p, vec2(-0.36, -0.44), vec2(-0.78, 0.0)), Segment(p, vec2(-0.78, 0.0), vec2(-0.36, 0.44))), min(Segment(p, vec2(0.36, -0.44), vec2(0.78, 0.0)), Segment(p, vec2(0.78, 0.0), vec2(0.36, 0.44)))), Segment(p, vec2(0.14, -0.60), vec2(-0.14, 0.60))) - r;
    else if (icon == ICON_SPEAKER) d = min(min(RoundedBox(p - vec2(-0.52, 0.0), vec2(0.18, 0.22), 0.02), Triangle(p, vec2(-0.62, 0.0), vec2(0.0, -0.58), vec2(0.0, 0.58))), min(Arc(p - vec2(0.0, 0.0), 0.36, vec2(1.0, 0.0), 0.55), Arc(p - vec2(0.0, 0.0), 0.68, vec2(1.0, 0.0), 0.55)) - r);
    else if (icon == ICON_SPARKLES) d = min(Star(p - vec2(-0.14, 0.10), 0.62), Star(p - vec2(0.52, -0.50), 0.30));
    else if (icon == ICON_GRID) d = min(abs(RoundedBox(p, vec2(0.66), 0.06)), min(min(abs(p.x - 0.22), abs(p.x + 0.22)) + 1e2 * step(0.66, abs(p.y)), min(abs(p.y - 0.22), abs(p.y + 0.22)) + 1e2 * step(0.66, abs(p.x)))) - r * 0.8;
    else if (icon == ICON_MAGNET) d = min(min(Arc(p - vec2(0.0, 0.10), 0.46, vec2(0.0, 1.0), 0.0), min(Segment(p, vec2(-0.46, 0.10), vec2(-0.46, -0.58)), Segment(p, vec2(0.46, 0.10), vec2(0.46, -0.58)))) - r * 1.9, 1e3);
    else if (icon == ICON_FILTER) d = min(min(Segment(p, vec2(-0.70, -0.46), vec2(0.70, -0.46)), Segment(p, vec2(-0.44, 0.0), vec2(0.44, 0.0))), Segment(p, vec2(-0.18, 0.46), vec2(0.18, 0.46))) - r * 1.1;
    else if (icon == ICON_MORE) d = min(length(p) - 0.15, min(length(p - vec2(0.0, -0.52)) - 0.15, length(p - vec2(0.0, 0.52)) - 0.15));
    else if (icon == ICON_MOUNTAIN) d = min(Triangle(p, vec2(-0.80, 0.56), vec2(-0.18, -0.56), vec2(0.44, 0.56)), Triangle(p, vec2(0.04, 0.56), vec2(0.42, -0.10), vec2(0.82, 0.56))) - 0.03;
    else if (icon == ICON_WAVE) d = min(abs(p.y + 0.30 - 0.14 * sin(p.x * 6.0)), abs(p.y - 0.26 - 0.14 * sin(p.x * 6.0))) * 0.8 + 1e2 * step(0.76, abs(p.x)) - r;
    else if (icon == ICON_PICTURE) d = min(abs(RoundedBox(p, vec2(0.74, 0.60), 0.10)) - r, min(Triangle(p, vec2(-0.56, 0.42), vec2(-0.14, -0.10), vec2(0.28, 0.42)), min(Triangle(p, vec2(0.06, 0.42), vec2(0.32, 0.08), vec2(0.58, 0.42)), length(p - vec2(0.32, -0.24)) - 0.11)));
    else if (icon == ICON_SPHERE) d = min(abs(length(p) - 0.70) - r, Arc(p - vec2(0.0), 0.42, vec2(-0.7071, -0.7071), 0.62) - r);
    else if (icon == ICON_FILM) d = min(abs(RoundedBox(p - vec2(0.0, 0.14), vec2(0.72, 0.50), 0.06)) - r, min(Segment(p, vec2(-0.72, -0.14), vec2(0.72, -0.14)), min(Segment(p, vec2(-0.70, -0.46), vec2(0.66, -0.72)), min(Segment(p, vec2(-0.30, -0.16), vec2(-0.14, -0.54)), Segment(p, vec2(0.16, -0.16), vec2(0.32, -0.62))))) - r);
    else if (icon == ICON_LETTER) d = min(min(Segment(p, vec2(-0.56, -0.60), vec2(0.56, -0.60)), Segment(p, vec2(0.0, -0.60), vec2(0.0, 0.64))), Segment(p, vec2(-0.20, 0.64), vec2(0.20, 0.64))) - r * 1.1;
    else if (icon == ICON_TARGET) d = min(min(abs(length(p) - 0.48), length(p) - 0.04), min(min(Segment(p, vec2(0.0, -0.80), vec2(0.0, -0.40)), Segment(p, vec2(0.0, 0.80), vec2(0.0, 0.40))), min(Segment(p, vec2(-0.80, 0.0), vec2(-0.40, 0.0)), Segment(p, vec2(0.80, 0.0), vec2(0.40, 0.0))))) - r;
    else if (icon == ICON_MAXIMIZE) d = min(min(Segment(abs(p), vec2(0.66, 0.66), vec2(0.66, 0.26)), Segment(abs(p), vec2(0.66, 0.66), vec2(0.26, 0.66))), 1e3) - r;
    else if (icon == ICON_REFRESH) d = min(Arc(p, 0.56, vec2(-0.6, 0.8), -0.82), min(Segment(p, vec2(0.56, -0.66), vec2(0.52, -0.20)), Segment(p, vec2(0.06, -0.26), vec2(0.52, -0.20)))) - r;
    else if (icon == ICON_TRASH) d = min(min(Segment(p, vec2(-0.64, -0.48), vec2(0.64, -0.48)), Segment(p, vec2(-0.20, -0.72), vec2(0.20, -0.72))), min(Segment(p, vec2(-0.48, -0.48), vec2(-0.38, 0.72)), min(Segment(p, vec2(0.48, -0.48), vec2(0.38, 0.72)), Segment(p, vec2(-0.38, 0.72), vec2(0.38, 0.72))))) - r;
    else if (icon == ICON_MENU) d = min(Segment(p, vec2(-0.62, 0.0), vec2(0.62, 0.0)), min(Segment(p, vec2(-0.62, -0.46), vec2(0.62, -0.46)), Segment(p, vec2(-0.62, 0.46), vec2(0.62, 0.46)))) - r;
    else if (icon == ICON_LINK) d = min(min(abs(length(p - vec2(-0.44, 0.40)) - 0.26), abs(length(p - vec2(0.44, -0.40)) - 0.26)), Segment(p, vec2(-0.24, 0.22), vec2(0.24, -0.22))) - r;
    else if (icon == ICON_HAMMER) d = min(Segment(p, vec2(-0.60, 0.66), vec2(0.12, -0.10)) - r * 1.6, Turned(p - vec2(0.24, -0.26), vec2(0.46, 0.20)));
    else if (icon == ICON_TERMINAL) d = min(abs(RoundedBox(p, vec2(0.76, 0.60), 0.10)), min(min(Segment(p, vec2(-0.46, -0.24), vec2(-0.16, 0.02)), Segment(p, vec2(-0.16, 0.02), vec2(-0.46, 0.28))), Segment(p, vec2(0.04, 0.28), vec2(0.42, 0.28)))) - r;
    else if (icon == ICON_GAMEPAD) d = min(abs(RoundedBox(p, vec2(0.80, 0.46), 0.42)) - r, min(min(Segment(p, vec2(-0.60, 0.0), vec2(-0.24, 0.0)), Segment(p, vec2(-0.42, -0.18), vec2(-0.42, 0.18))) - r, min(length(p - vec2(0.30, 0.12)) - 0.10, length(p - vec2(0.54, -0.12)) - 0.10)));
    else if (icon == ICON_CHART) d = min(min(RoundedBox(p - vec2(-0.48, 0.34), vec2(0.15, 0.34), 0.03), RoundedBox(p - vec2(0.0, 0.0), vec2(0.15, 0.68), 0.03)), RoundedBox(p - vec2(0.48, 0.18), vec2(0.15, 0.50), 0.03));
    else if (icon == ICON_CURSOR) d = min(Triangle(p, vec2(-0.40, -0.76), vec2(0.50, 0.14), vec2(-0.40, 0.46)), Segment(p, vec2(-0.04, 0.10), vec2(0.22, 0.68)) - r * 1.4);
    else if (icon == ICON_CURVE) d = min(Segment(p, vec2(-0.66, 0.50), vec2(-0.20, -0.30)), min(Segment(p, vec2(-0.20, -0.30), vec2(0.20, 0.30)), min(Segment(p, vec2(0.20, 0.30), vec2(0.66, -0.50)), min(length(p - vec2(-0.66, 0.50)) - 0.10, length(p - vec2(0.66, -0.50)) - 0.10)))) - r;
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
