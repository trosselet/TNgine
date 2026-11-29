// Shared declarations of the scene renderer (must match TNgine::SceneRenderer).

#ifndef TNGINE_MESH_GLSL
#define TNGINE_MESH_GLSL

#include "bindless.glsl"

struct FrameData
{
    mat4 viewProjection;
    vec4 cameraPosition;
    vec4 lightDirection;   // xyz: direction the light travels, w: intensity
    vec4 lightColor;       // rgb: colour, a: ambient
};

struct ObjectData
{
    mat4 model;
    mat4 normal;           // inverse-transpose of model
    vec4 color;            // base colour, sRGB + alpha
    vec4 emissive;         // rgb: sRGB colour, a: strength
    vec4 surface;          // x: metallic, y: roughness, z: normal scale, w: occlusion strength
    uvec4 textures0;       // x: base colour, y: sampler, z: normal (0 = none), w: metallic-roughness
    uvec4 textures1;       // x: occlusion, y: emissive
};

TNG_BUFFER_ARRAY(FrameData, tngFrame);
TNG_BUFFER_ARRAY(ObjectData, tngObjects);

layout(push_constant) uniform PushConstants
{
    uint frameBuffer;
    uint objectBuffer;
    uint objectIndex;
} pc;

#endif
