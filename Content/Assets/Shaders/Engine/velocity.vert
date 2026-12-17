#version 450

// How far each moving object moved on screen since the previous frame (temporal anti-aliasing).
// Drawn over the scene's depth where it is equal: the position must be computed as mesh.vert does.

#include "velocity.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inNormal;   // (the mesh's layout)
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec4 outNow;
layout(location = 1) out vec4 outBefore;

invariant gl_Position;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[pc.objectIndex];
    Motion motion = tngMotions[pc.motionBuffer].items[pc.motionIndex];

    vec4 world = WorldPosition(frame, object, uint(gl_VertexIndex), inPosition);
    gl_Position = frame.viewProjection * world;
    outNow = frame.steadyViewProjection * world;

    object.model = motion.model;
    object.skin.z = motion.pose.x;
    object.morph.z = motion.pose.y;
    object.morph.w = motion.pose.z;
    outBefore = frame.previousViewProjection * WorldPosition(frame, object, uint(gl_VertexIndex), inPosition);
}
