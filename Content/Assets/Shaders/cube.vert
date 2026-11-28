#version 450

#include "common.glsl"

layout(location = 0) in vec3 inPosition;
layout(location = 1) in vec3 inColor;

layout(location = 0) out vec3 outColor;

layout(push_constant) uniform PushConstants
{
    float time;
    float aspect;
} pc;

void main()
{
    mat4 model = rotateY(pc.time * 0.8) * rotateX(pc.time * 0.5);
    mat4 view  = translate(vec3(0.0, 0.0, -2.5));
    mat4 proj  = perspective(radians(60.0), pc.aspect, 0.1, 100.0);

    gl_Position = proj * view * model * vec4(inPosition, 1.0);
    outColor = inColor;
}
