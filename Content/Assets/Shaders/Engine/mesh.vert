#version 450

#include "mesh.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 outWorldPosition;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[pc.objectIndex];

    vec4 world = object.model * vec4(inPosition, 1.0);
    outWorldPosition = world.xyz;
    outNormal = mat3(object.normal) * inNormal;
    outUV = inUV;

    gl_Position = frame.viewProjection * world;
}
