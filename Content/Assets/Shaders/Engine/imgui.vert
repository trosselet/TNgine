#version 450

#include "bindless.glsl"

layout(location = 0) in vec2 inPosition;
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec4 inColor;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec4 outColor;

// Must match UI::ImGuiRenderer::PushConstants.
layout(push_constant) uniform PushConstants
{
    vec2 scale;
    vec2 translate;
    uint textureIndex;
    uint samplerIndex;
    uint flags;
} pc;

const uint FLAG_LINEARIZE_COLORS = 1u;

void main()
{
    outUV = inUV;
    outColor = inColor;

    // ImGui colours are sRGB; the back buffer encodes linear -> sRGB on write.
    if ((pc.flags & FLAG_LINEARIZE_COLORS) != 0u)
    {
        outColor.rgb = SrgbToLinear(outColor.rgb);
    }

    gl_Position = vec4(inPosition * pc.scale + pc.translate, 0.0, 1.0);
}
