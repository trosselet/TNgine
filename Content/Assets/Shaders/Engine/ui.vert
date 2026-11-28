#version 450

#include "bindless.glsl"

layout(location = 0) in vec2 inPosition;   // pixels
layout(location = 1) in vec2 inUV;
layout(location = 2) in vec2 inLocal;      // pixels from the shape centre
layout(location = 3) in vec4 inShape;      // half size, radius, border width / blur
layout(location = 4) in vec4 inFill;       // sRGB
layout(location = 5) in vec4 inBorder;     // sRGB
layout(location = 6) in uint inTexture;
layout(location = 7) in uint inMode;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec2 outLocal;
layout(location = 2) flat out vec4 outShape;
layout(location = 3) flat out vec4 outFill;
layout(location = 4) flat out vec4 outBorder;
layout(location = 5) flat out uint outTexture;
layout(location = 6) flat out uint outMode;

// Must match UI::UIRenderer::PushConstants.
layout(push_constant) uniform PushConstants
{
    vec2 screenSize;
    uint samplerIndex;
    uint flags;
} pc;

const uint FLAG_LINEARIZE_COLORS = 1u;

void main()
{
    outUV = inUV;
    outLocal = inLocal;
    outShape = inShape;
    outTexture = inTexture;
    outMode = inMode;

    outFill = inFill;
    outBorder = inBorder;
    if ((pc.flags & FLAG_LINEARIZE_COLORS) != 0u)
    {
        outFill.rgb = SrgbToLinear(outFill.rgb);
        outBorder.rgb = SrgbToLinear(outBorder.rgb);
    }

    // Pixels (top-left origin) -> Y-up NDC.
    vec2 ndc = inPosition / pc.screenSize * 2.0 - 1.0;
    gl_Position = vec4(ndc.x, -ndc.y, 0.0, 1.0);
}
