#version 450

// A soft round particle: full in the middle, fading to nothing at the edge.

layout(location = 0) in vec4 inColor;
layout(location = 1) in vec2 inUv;
layout(location = 2) in flat float inAdditive;
layout(location = 0) out vec4 outColor;

void main()
{
    float r2 = dot(inUv, inUv);
    if (r2 >= 1.0) discard;
    float falloff = (1.0 - r2) * (1.0 - r2);
    // Premultiplied blending (src + dst * (1 - a)): alpha-blended particles cover what is behind,
    // additive ones (alpha 0) only add light. Both kinds share one sorted draw.
    float alpha = inColor.a * falloff;
    outColor = vec4(inColor.rgb * alpha, inAdditive > 0.5 ? 0.0 : alpha);
}
