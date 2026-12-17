#version 450

// The movement since the previous frame, in UV (0..1 across the screen, down).

layout(location = 0) in vec4 inNow;
layout(location = 1) in vec4 inBefore;
layout(location = 0) out vec2 outVelocity;

void main()
{
    vec2 now = inNow.xy / max(inNow.w, 1e-5);
    vec2 before = inBefore.w > 1e-5 ? inBefore.xy / inBefore.w : now;
    outVelocity = (now - before) * vec2(0.5, -0.5);
}
