#version 450

// Water surface: a grid made from the vertex index (no vertex buffer), raised by the waves.

#include "water.glsl"

layout(location = 0) out vec3 outWorldPosition;
layout(location = 1) out vec2 outPlane;   // the water's own X and Z

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    WaterData water = tngWater[pc.objectBuffer].items[pc.objectIndex];

    uint cell = uint(gl_VertexIndex) / 6u;
    const vec2 corners[6] = vec2[6](vec2(0, 0), vec2(0, 1), vec2(1, 1), vec2(0, 0), vec2(1, 1), vec2(1, 0));
    vec2 grid = vec2(cell % water.scene.z, cell / water.scene.z) + corners[uint(gl_VertexIndex) % 6u];
    vec2 p = (grid / vec2(water.scene.zw) - 0.5) * water.placement.zw;

    float c = water.placement.x, s = water.placement.y;
    vec3 world = water.origin.xyz + vec3(c * p.x + s * p.y, Wave(water, p).x, -s * p.x + c * p.y);
    outWorldPosition = world;
    outPlane = p;
    gl_Position = frame.viewProjection * vec4(world, 1.0);
}
