// Shared declarations of the post-processing passes (must match SceneRenderer::PostConstants).

#ifndef TNGINE_POST_GLSL
#define TNGINE_POST_GLSL

#include "bindless.glsl"

layout(push_constant) uniform PostConstants
{
    uint source;
    uint samplerIndex;
    uint bloom;            // bloom texture (tone map pass), 0 = none
    uint mode;             // tone map: 0 none, 1 neutral, 2 ACES, 3 overdraw (layers in red, shown as heat), 4 as it is; bloom: 1 = first downsample
    vec2 texelSize;        // of the source texture
    float exposure;
    float bloomIntensity;
    float threshold;
    // Colour grading (tone map pass).
    float temperature;
    float tint;
    float contrast;
    float saturation;
    float vignette;
    uint occlusion;        // tone map: ambient occlusion texture (0 = none)
    uint autoExposure;     // tone map: 1 x 1 texture that multiplies the exposure (0 = none)
    uint lut;              // tone map: colour table, N slices side by side (0 = none)
    float lutStrength;
    float sharpen;         // tone map: 0 none (gives back what the temporal anti-aliasing softens)
} pc;

float Luminance(vec3 c)
{
    return dot(c, vec3(0.2126, 0.7152, 0.0722));
}

#endif
