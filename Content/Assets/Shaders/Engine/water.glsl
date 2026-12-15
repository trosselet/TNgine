// Shared by the water shaders (must match SceneRenderer::WaterData and Water::Wave).

#ifndef TNGINE_WATER_GLSL
#define TNGINE_WATER_GLSL

#include "mesh.glsl"

struct WaterData
{
    vec4 origin;       // xyz, w: time in seconds
    vec4 placement;    // x: cos, y: sin of the turn around Y, zw: size in metres
    vec4 shallow;      // rgb: sRGB, a: clarity (metres)
    vec4 deep;         // rgb: sRGB, a: foam width (metres of depth)
    vec4 waves;        // x: height, y: length, z: speed, w: ripples
    uvec4 scene;       // x: scene depth, y: point sampler, z: cells along X, w: cells along Z
    vec4 target;       // xy: 1 / target size in pixels
};

TNG_BUFFER_ARRAY(WaterData, tngWater);

// Height (x) and slope along X and Z (yz) of the waves at a point of the water's plane.
vec3 Wave(WaterData water, vec2 p)
{
    float k = 6.2831853 / max(water.waves.y, 0.1);
    float t = water.origin.w * water.waves.z;
    const vec2 direction[4] = vec2[4](vec2(0.91, 0.41), vec2(-0.36, 0.93), vec2(0.64, -0.77), vec2(-0.98, -0.21));
    const vec3 shape[4] = vec3[4](vec3(0.46, 1.0, 1.10), vec3(0.28, 1.73, 1.62), vec3(0.17, 2.91, 2.35), vec3(0.09, 4.67, 3.40));   // share, frequency, speed
    vec3 result = vec3(0.0);
    for (int i = 0; i < 4; ++i)
    {
        float frequency = k * shape[i].y;
        float phase = dot(p, direction[i]) * frequency + t * shape[i].z;
        result.x += shape[i].x * sin(phase);
        result.yz += shape[i].x * cos(phase) * frequency * direction[i];
    }
    return result * water.waves.x;
}

#endif
