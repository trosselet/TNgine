// Shared declarations of the ambient occlusion passes (must match SceneRenderer::AoConstants).

#ifndef TNGINE_SSAO_GLSL
#define TNGINE_SSAO_GLSL

#define TNGINE_OWN_PUSH_CONSTANTS
#include "mesh.glsl"

layout(push_constant) uniform AoConstants
{
    uint frameBuffer;
    uint depth;            // the scene's depth (full resolution)
    uint samplerIndex;     // point sampler (depth is not filtered)
    uint source;           // blur: the raw occlusion
    vec2 depthTexel;       // 1 / depth size
    vec2 targetTexel;      // 1 / this pass's target size
    float radius;          // metres
    float intensity;
} pc;

// World position under a screen point (uv row 0 is the top, NDC Y up). Far plane: depth 1.
// Snapped to the centre of a depth texel: a half resolution pixel's centre is on the border of two,
// where rounding picks either, depending on the size (dark lines across flat ground). The small
// push makes that choice always the same.
vec3 WorldAt(FrameData frame, vec2 uv, out float depth)
{
    uv = (floor(uv / pc.depthTexel + 0.01) + 0.5) * pc.depthTexel;
    depth = SampleTexture(pc.depth, pc.samplerIndex, uv).r;
    vec2 ndc = vec2(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0);
    vec4 p = frame.inverseViewProjection * vec4(ndc, depth, 1.0);
    return p.xyz / p.w;
}

#endif
