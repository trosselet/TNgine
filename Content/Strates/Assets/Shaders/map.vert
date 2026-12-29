#version 450
#include "frame.glsl"

// The small map (Game/Render/MapPicture.h): a square on the view. pc.origin: left, top, right, bottom, 0..1.
layout(location = 0) out vec2 outPlace;   // 0..1 across it

void main()
{
    const vec2 corners[6] = vec2[](vec2(0, 0), vec2(1, 0), vec2(1, 1), vec2(1, 1), vec2(0, 1), vec2(0, 0));
    outPlace = corners[gl_VertexIndex];
    vec2 at = mix(pc.origin.xy, pc.origin.zw, outPlace) * 2.0 - 1.0;
    gl_Position = vec4(at.x, -at.y, 0.0, 1.0);   // up is up here
}
