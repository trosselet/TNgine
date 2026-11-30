#version 450

// Particles (Scene/Particles.h): 6 vertices per particle, a camera-facing quad built here from a
// bindless storage buffer (no vertex buffer). Drawn in the HDR pass after the opaque objects.

#include "mesh.glsl"

struct ParticleData
{
    vec4 positionSize;   // xyz world, w: size (diameter)
    vec4 color;          // sRGB + alpha
    vec4 params;         // x: rotation, y: intensity, z: 1 additive / 0 alpha blended
};

TNG_BUFFER_ARRAY(ParticleData, tngParticles);

layout(location = 0) out vec4 outColor;
layout(location = 1) out vec2 outUv;   // -1..1 across the disc
layout(location = 2) out flat float outAdditive;

const vec2 kCorners[6] = vec2[](vec2(-1, -1), vec2(1, -1), vec2(1, 1), vec2(-1, -1), vec2(1, 1), vec2(-1, 1));

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ParticleData p = tngParticles[pc.objectBuffer].items[gl_VertexIndex / 6];
    vec2 corner = kCorners[gl_VertexIndex % 6];

    // The camera's plane: right and up from its forward axis.
    vec3 forward = normalize(frame.cameraForward.xyz);
    vec3 worldUp = abs(forward.y) > 0.99 ? vec3(0.0, 0.0, 1.0) : vec3(0.0, 1.0, 0.0);
    vec3 right = normalize(cross(forward, worldUp));
    vec3 up = cross(right, forward);

    float c = cos(p.params.x), s = sin(p.params.x);
    vec2 turned = vec2(corner.x * c - corner.y * s, corner.x * s + corner.y * c);
    vec3 position = p.positionSize.xyz + (right * turned.x + up * turned.y) * (p.positionSize.w * 0.5);

    outColor = vec4(SrgbToLinear(p.color.rgb) * p.params.y, p.color.a);
    outUv = corner;
    outAdditive = p.params.z;
    gl_Position = frame.viewProjection * vec4(position, 1.0);
}
