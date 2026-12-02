#version 450

// Shadow casters: positions only, into the light clip space of one cascade.

#include "mesh.glsl"

layout(location = 0) in vec3 inPosition;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[pc.objectIndex + gl_InstanceIndex];
    gl_Position = ShadowPassMatrix(frame, pc.cascade) * object.model * (SkinMatrix(object, uint(gl_VertexIndex)) * vec4(inPosition, 1.0));
}
