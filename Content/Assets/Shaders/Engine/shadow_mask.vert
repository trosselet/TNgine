#version 450

// Cut-out shadow casters (alpha mask): positions and texture coordinates.

#include "mesh.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec2 outUV;
layout(location = 1) flat out uint outObject;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    uint objectIndex = pc.objectIndex + gl_InstanceIndex;
    ObjectData object = tngObjects[pc.objectBuffer].items[objectIndex];
    outUV = inUV;
    outObject = objectIndex;
    gl_Position = ShadowPassMatrix(frame, pc.cascade) * object.model * (SkinMatrix(object, uint(gl_VertexIndex)) * vec4(inPosition, 1.0));
}
