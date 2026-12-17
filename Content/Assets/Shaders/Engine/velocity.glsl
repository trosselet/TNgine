// Shared by velocity.vert / velocity.frag (must match SceneRenderer::VelocityConstants).

#ifndef TNGINE_VELOCITY_GLSL
#define TNGINE_VELOCITY_GLSL

#define TNGINE_OWN_PUSH_CONSTANTS
#include "mesh.glsl"

// Where a moving object was in the previous frame.
struct Motion
{
    mat4 model;
    uvec4 pose;            // x: first joint matrix, y: first morph weight, z: morph weights (in this frame's buffers)
};

TNG_BUFFER_ARRAY(Motion, tngMotions);

layout(push_constant) uniform VelocityConstants
{
    uint frameBuffer;
    uint objectBuffer;
    uint objectIndex;
    uint motionBuffer;
    uint motionIndex;
} pc;

#endif
