#version 450
#include "frame.glsl"

// pc.extra: what is in the middle (cells), where one looks, blocks shown; pc.pass: the cells; pc.atlas: how many a side.
layout(set = 0, binding = 2, std430) readonly buffer CellBlock { uint cells[]; } maps[];
layout(location = 0) in vec2 inPlace;
layout(location = 0) out vec4 outColor;

void main()
{
    vec2 away = (inPlace - 0.5) * pc.extra.w;            // blocks from the middle
    ivec2 cell = clamp(ivec2(floor(pc.extra.xy + away)), ivec2(0), ivec2(int(pc.atlas) - 1));
    uint value = maps[pc.pass].cells[cell.y * int(pc.atlas) + cell.x];
    vec3 color = vec3(value & 255u, (value >> 8) & 255u, (value >> 16) & 255u) / 255.0;
    color *= color;
    if (value == 0u) color = vec3(0.020, 0.013, 0.012);

    // An arrow in the middle: chalk, with a dark edge.
    float s = sin(pc.extra.z), c = cos(pc.extra.z);
    vec2 p = vec2(away.x * c - away.y * s, away.x * s + away.y * c);   // it points to -y
    float side = abs(p.x) * 0.92 - (p.y + 2.9) * 0.39;                 // its two long sides, from the tip
    float back = p.y - 1.1 - 0.6 * abs(p.x);                           // and the notch behind
    float edge = max(side, back * 0.86);
    if (edge < 0.85) color = vec3(0.025, 0.012, 0.010);
    if (edge < 0.0) color = vec3(1.0, 0.92, 0.75);
    outColor = vec4(color, 1.0);
}
