#version 450

// Temporal anti-aliasing: every frame sees the scene a fraction of a pixel aside (the camera's
// jitter); each is blended into the picture built by the previous ones, taken where the surface was
// then. What no longer matches (uncovered, lit otherwise) is brought back to this frame's colours.
// The ambient occlusion is applied here, so its grain is averaged too.

#define TNGINE_OWN_PUSH_CONSTANTS
#include "mesh.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

layout(push_constant) uniform TaaConstants     // must match SceneRenderer::TaaConstants
{
    uint frameBuffer;
    uint color;            // this frame, HDR
    uint depth;
    uint velocity;         // moving objects' (kNoVelocity elsewhere)
    uint history;          // 0: none, start from this frame
    uint occlusion;        // 0: none
    uint pointSampler;
    uint linearSampler;
    vec2 texel;            // 1 / size
    vec2 jitter;           // how far aside this frame is, in pixels (down)
    float blend;           // of this frame
} pc;

// Weighted by brightness: a tiny, very bright spot would flicker for many frames otherwise.
vec3 Compress(vec3 c) { return c / (1.0 + dot(c, vec3(0.2126, 0.7152, 0.0722))); }
vec3 Expand(vec3 c) { return c / max(1.0 - dot(c, vec3(0.2126, 0.7152, 0.0722)), 1e-4); }
vec3 ToYCoCg(vec3 c) { return vec3(dot(c, vec3(0.25, 0.5, 0.25)), 0.5 * (c.r - c.b), dot(c, vec3(-0.25, 0.5, -0.25))); }
vec3 FromYCoCg(vec3 c) { return vec3(c.x + c.y - c.z, c.x + c.z, c.x - c.y - c.z); }

vec3 Current(vec2 uv)
{
    vec3 c = SampleTexture(pc.color, pc.pointSampler, uv).rgb;
    if (any(isnan(c)) || any(isinf(c)))
        return vec3(0.0);   // (it would stay in the history for ever)
    if (pc.occlusion != 0u)
        c *= SampleTexture(pc.occlusion, pc.linearSampler, uv).r;
    return ToYCoCg(Compress(clamp(c, vec3(0.0), vec3(60000.0))));
}

// Catmull-Rom filtering in 5 bilinear reads: the history is read between pixels again and again,
// a bilinear filter would blur it more each frame.
vec3 History(vec2 uv)
{
    vec2 position = uv / pc.texel;
    vec2 center = floor(position - 0.5) + 0.5;
    vec2 f = position - center;
    vec2 w0 = f * (-0.5 + f * (1.0 - 0.5 * f));
    vec2 w1 = 1.0 + f * f * (-2.5 + 1.5 * f);
    vec2 w2 = f * (0.5 + f * (2.0 - 1.5 * f));
    vec2 w3 = f * f * (-0.5 + 0.5 * f);
    vec2 w12 = w1 + w2;
    vec2 p0 = (center - 1.0) * pc.texel, p3 = (center + 2.0) * pc.texel, p12 = (center + w2 / w12) * pc.texel;
    vec4 sum = vec4(SampleTexture(pc.history, pc.linearSampler, vec2(p12.x, p0.y)).rgb, 1.0) * (w12.x * w0.y);
    sum += vec4(SampleTexture(pc.history, pc.linearSampler, vec2(p0.x, p12.y)).rgb, 1.0) * (w0.x * w12.y);
    sum += vec4(SampleTexture(pc.history, pc.linearSampler, p12).rgb, 1.0) * (w12.x * w12.y);
    sum += vec4(SampleTexture(pc.history, pc.linearSampler, vec2(p3.x, p12.y)).rgb, 1.0) * (w3.x * w12.y);
    sum += vec4(SampleTexture(pc.history, pc.linearSampler, vec2(p12.x, p3.y)).rgb, 1.0) * (w12.x * w3.y);
    return ToYCoCg(Compress(max(sum.rgb / sum.w, vec3(0.0))));
}

// Where what is seen here was on screen: moving objects say it, the camera's own movement is found
// from the depth for the rest.
vec2 MotionAt(FrameData frame, vec2 uv, float depth)
{
    vec2 velocity = SampleTexture(pc.velocity, pc.pointSampler, uv).rg;
    if (velocity.x < 5.0)
        return velocity;
    vec4 clip = vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, depth, 1.0);
    vec4 world = frame.inverseViewProjection * clip;
    world /= world.w;
    vec4 now = frame.steadyViewProjection * world, before = frame.previousViewProjection * world;
    if (depth >= 1.0)
    {
        vec4 direction = vec4(world.xyz - frame.cameraPosition.xyz, 0.0);   // the sky: turning only
        vec4 a = frame.steadyViewProjection * direction, b = frame.previousViewProjection * direction;
        if (a.w > 1e-4 && b.w > 1e-4) { now = a; before = b; }
    }
    if (before.w <= 1e-5 || now.w <= 1e-5)
        return vec2(0.0);
    return (now.xy / now.w - before.xy / before.w) * vec2(0.5, -0.5);
}

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];

    // Around the pixel: the colours allowed, the nearest surface (edges move with what is in front),
    // and the picture as seen from the pixel's true centre.
    vec3 mean = vec3(0.0), square = vec3(0.0), color = vec3(0.0);
    float total = 0.0, nearest = 2.0;
    vec2 nearestUV = inUV;
    for (int y = -1; y <= 1; ++y)
    {
        for (int x = -1; x <= 1; ++x)
        {
            vec2 uv = inUV + vec2(x, y) * pc.texel;
            vec3 c = Current(uv);
            mean += c;
            square += c * c;
            vec2 d = vec2(x, y) - pc.jitter;
            float w = exp(-2.29 * dot(d, d));
            color += c * w;
            total += w;
            float depth = SampleTexture(pc.depth, pc.pointSampler, uv).r;
            if (depth < nearest)
            {
                nearest = depth;
                nearestUV = uv;
            }
        }
    }
    color /= total;
    mean /= 9.0;
    vec3 deviation = sqrt(max(square / 9.0 - mean * mean, vec3(0.0)));

    vec2 before = inUV - MotionAt(frame, nearestUV, nearest);
    if (pc.history != 0u && before == clamp(before, vec2(0.0), vec2(1.0)))
    {
        // Into the box of this frame's colours, towards its middle.
        vec3 history = History(before);
        vec3 extent = deviation * 1.25 + 1e-4;
        vec3 offset = history - mean;
        vec3 outside = abs(offset / extent);
        float most = max(outside.x, max(outside.y, outside.z));
        if (most > 1.0)
            history = mean + offset / most;
        color = mix(history, color, pc.blend);
    }
    outColor = vec4(Expand(max(FromYCoCg(color), vec3(0.0))), 1.0);
}
