#version 450

#include "mesh.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec3 outWorldPosition;
layout(location = 1) out vec3 outNormal;
layout(location = 2) out vec2 outUV;
layout(location = 3) flat out uint outObject;   // instancing: this copy's object

invariant gl_Position;   // velocity.vert computes the very same

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    uint objectIndex = pc.objectIndex + gl_InstanceIndex;   // the first object of the batch, then one per instance
    ObjectData object = tngObjects[pc.objectBuffer].items[objectIndex];
    outObject = objectIndex;

    mat4 skin = SkinMatrix(object, uint(gl_VertexIndex));
    vec4 world = WorldPosition(frame, object, uint(gl_VertexIndex), inPosition);
    outWorldPosition = world.xyz;
    outNormal = mat3(object.normal) * (mat3(skin) * (inNormal + MorphOffset(object, uint(gl_VertexIndex), 1u)));
    outUV = inUV;

    gl_Position = frame.viewProjection * world;
}
