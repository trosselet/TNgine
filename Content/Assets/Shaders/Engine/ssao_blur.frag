#version 450

// Blurs the raw ambient occlusion (4 x 4 texels) without bleeding over depth edges: a texel counts
// less the further its depth is from the centre's. Read at their centres: each of the block once.

#include "ssao.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

float ViewDistance(FrameData frame, vec2 uv)
{
    float depth;
    vec3 p = WorldAt(frame, uv, depth);
    return depth >= 1.0 ? 1e6 : dot(p - frame.cameraPosition.xyz, frame.cameraForward.xyz);
}

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    float center = ViewDistance(frame, inUV);
    float total = 0.0, weights = 0.0;
    for (int y = -2; y < 2; ++y)
    {
        for (int x = -2; x < 2; ++x)
        {
            vec2 uv = inUV + vec2(x, y) * pc.targetTexel;
            float d = ViewDistance(frame, uv);
            float w = 1.0 / (1e-3 + abs(d - center) / max(center * 0.02, 1e-3));
            w = min(w, 1.0);
            total += SampleTexture(pc.source, pc.samplerIndex, uv).r * w;
            weights += w;
        }
    }
    float ao = weights > 0.0 ? total / weights : 1.0;
    outColor = vec4(ao, ao, ao, 1.0);
}
