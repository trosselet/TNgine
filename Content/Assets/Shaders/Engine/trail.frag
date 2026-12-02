#version 450

// A trail's ribbon: full along its middle, soft towards its edges (premultiplied blending).

layout(location = 0) in vec4 inColor;
layout(location = 1) in float inAcross;
layout(location = 2) in flat float inAdditive;
layout(location = 0) out vec4 outColor;

void main()
{
    float edge = 1.0 - inAcross * inAcross;
    float alpha = clamp(inColor.a, 0.0, 1.0) * edge;
    outColor = vec4(inColor.rgb * alpha, inAdditive > 0.5 ? 0.0 : alpha);
}
