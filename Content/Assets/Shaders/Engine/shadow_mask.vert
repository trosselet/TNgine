#version 450

// Cut-out shadow casters (alpha mask): positions and texture coordinates.

#include "mesh.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec2 outUV;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[pc.objectIndex];
    outUV = inUV;
    gl_Position = frame.shadowMatrices[pc.cascade] * object.model * vec4(inPosition, 1.0);
}
