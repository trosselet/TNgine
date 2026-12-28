// Shared by every shader of Strates: the engine's bindless tables (as Engine/bindless.glsl declares
// them) and the data of the frame (App/VoxelRenderer.h).

#ifndef STRATES_FRAME_GLSL
#define STRATES_FRAME_GLSL

#extension GL_EXT_nonuniform_qualifier : require

struct FrameData
{
    mat4 viewProjection;
    mat4 inverseViewProjection;
    vec4 eye;            // xyz, w: time
    vec4 sunDirection;   // xyz, w: night
    vec4 sunLight;       // rgb, w: fog start
    vec4 skyLight;       // rgb, w: fog end
    vec4 zenith;         // rgb, w: under water (2: molten glass)
    vec4 horizon;        // rgb, w: the light there always is
};

layout(set = 0, binding = 0) uniform texture2D textures[];
layout(set = 0, binding = 1) uniform sampler samplers[];
layout(set = 0, binding = 2, std430) readonly buffer FrameBlock { FrameData data; } frames[];

layout(push_constant) uniform Push
{
    vec4 origin;
    vec4 extra;
    uint frameIndex;
    uint atlas;
    uint tileSampler;
    uint pass;
} pc;

#define frame frames[pc.frameIndex].data

vec3 SkyColor(vec3 direction)
{
    float up = clamp(direction.y, 0.0, 1.0);
    vec3 color = mix(frame.horizon.rgb, frame.zenith.rgb, 1.0 - pow(1.0 - up, 3.0));
    // Warmer towards the sun when it is low.
    float toward = max(dot(direction, frame.sunDirection.xyz), 0.0);
    color += frame.sunLight.rgb * pow(toward, 6.0) * 0.16 * (1.0 - up);
    if (frame.zenith.w > 1.5) return vec3(0.95, 0.36, 0.08);
    if (frame.zenith.w > 0.5) color = vec3(0.02, 0.16, 0.20) * (0.25 + frame.skyLight.g);
    return color;
}

#endif
