#version 450

// World text: the font's signed distance field, smoothed over about a pixel on screen whatever
// the distance (sharp up close, not shimmering far away). Premultiplied output.

#include "mesh.glsl"

layout(location = 0) in vec4 inColor;
layout(location = 1) in vec2 inUV;
layout(location = 0) out vec4 outColor;

// Must match UI::Font::kOnEdgeValue.
const float SDF_EDGE = 180.0 / 255.0;

void main()
{
    // objectIndex: the atlas; cascade: the sampler (see SceneRenderer).
    float dist = SampleTexture(pc.objectIndex, pc.cascade, inUV).r;
    float width = clamp(fwidth(dist) * 0.75, 1.0 / 255.0, 0.25);
    float alpha = smoothstep(SDF_EDGE - width, SDF_EDGE + width, dist) * clamp(inColor.a, 0.0, 1.0);
    if (alpha <= 0.002)
        discard;
    outColor = vec4(inColor.rgb * alpha, alpha);
}
