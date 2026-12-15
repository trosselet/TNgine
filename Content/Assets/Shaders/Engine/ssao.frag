#version 450

// Screen-space ambient occlusion (half resolution): how much of the hemisphere above each point
// the nearby geometry hides. Points around it on screen (a spiral turned per pixel) are put back in
// the world from the depth; those in front of its surface, within the radius, darken it. Creases,
// corners and the ground under objects get darker. Blurred next (ssao_blur.frag).

#include "ssao.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

const int kSamples = 12;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    float depth;
    vec3 p = WorldAt(frame, inUV, depth);
    if (depth >= 1.0)
    {
        outColor = vec4(1.0);   // the sky
        return;
    }

    // The surface normal from the neighbours' positions (the closer side: no smearing over edges).
    float dummy;
    vec3 right = WorldAt(frame, inUV + vec2(pc.depthTexel.x, 0.0), dummy);
    vec3 left = WorldAt(frame, inUV - vec2(pc.depthTexel.x, 0.0), dummy);
    vec3 down = WorldAt(frame, inUV + vec2(0.0, pc.depthTexel.y), dummy);
    vec3 up = WorldAt(frame, inUV - vec2(0.0, pc.depthTexel.y), dummy);
    vec3 dx = length(right - p) < length(p - left) ? right - p : p - left;
    vec3 dy = length(down - p) < length(p - up) ? down - p : p - up;
    vec3 n = normalize(cross(dx, dy));
    vec3 toEye = frame.cameraPosition.xyz - p;
    if (dot(n, toEye) < 0.0) n = -n;

    // The radius on screen: the point moved sideways by the radius, projected.
    vec3 side = normalize(cross(frame.cameraForward.xyz, abs(frame.cameraForward.y) > 0.99 ? vec3(1.0, 0.0, 0.0) : vec3(0.0, 1.0, 0.0)));
    vec4 c0 = frame.viewProjection * vec4(p, 1.0);
    vec4 c1 = frame.viewProjection * vec4(p + side * pc.radius, 1.0);
    float radiusPixels = abs(c1.x / c1.w - c0.x / c0.w) * 0.5 / pc.depthTexel.x;
    radiusPixels = clamp(radiusPixels, 2.0, 120.0);   // far: at least a few pixels; near: bounded (cache)

    // A different turn for each pixel of a 4 x 4 block: the 4 x 4 blur averages exactly one of
    // each, so no grain is left on flat ground.
    const int kOrder[16] = int[16](0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5);
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    float noise = float(kOrder[cell.y * 4 + cell.x]) / 16.0;
    float radius2 = pc.radius * pc.radius;
    float occlusion = 0.0;
    for (int i = 0; i < kSamples; ++i)
    {
        float t = (float(i) + 0.5) / float(kSamples);
        float angle = (float(i) * 2.39996 + noise * 6.28318);
        vec2 offset = vec2(cos(angle), sin(angle)) * (t * radiusPixels) * pc.depthTexel;
        float sampleDepth;
        vec3 q = WorldAt(frame, inUV + offset, sampleDepth);
        if (sampleDepth >= 1.0) continue;
        vec3 v = q - p;
        float vv = dot(v, v);
        float falloff = max(1.0 - vv / radius2, 0.0);   // far points do not count
        float cosine = dot(v, n) * inversesqrt(vv + 1e-6);
        occlusion += falloff * max(cosine - 0.05, 0.0);  // in front of the surface (a small bias: flat ground stays clear)
    }
    float ao = clamp(1.0 - pc.intensity * 3.0 * occlusion / float(kSamples), 0.0, 1.0);
    ao = ao * ao;   // a softer start, deeper creases
    outColor = vec4(ao, ao, ao, 1.0);
}
