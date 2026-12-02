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
    mat4 shadowMatrices[4];// world -> light clip space, per cascade
    vec4 cascadeSplits;    // view depth where each cascade ends
    vec4 cascadeTexels;    // world size of a shadow texel, per cascade
    vec4 cameraForward;    // xyz
    uvec4 shadow;          // x: shadow atlas (0 = none), y: compare sampler, z: cascades, w: texels per cascade
    uvec4 lights;          // x: light buffer, y: light count
    mat4 inverseViewProjection;
    vec4 skyTop;           // rgb sRGB, a: intensity
    vec4 skyHorizon;       // rgb sRGB, a: sun on / off
    vec4 skyGround;        // rgb sRGB, a: cos(sun radius)
    vec4 fog;              // rgb sRGB, a: density (0: none)
    vec4 fogParams;        // x: start distance, y: sun intensity
    uvec4 localShadows;    // x: spot / point shadow atlas (0 = none), y: tile buffer, z: tiles per row, w: texels per tile
};

struct ShadowTile
{
    mat4 viewProjection;   // world -> the map's clip space
    vec4 params;           // x: world size of a texel 1 m away
};

struct LightData
{
    vec4 position;         // xyz, w: range
    vec4 color;            // rgb, a: intensity
    vec4 direction;        // xyz: direction the light travels (spot), w: 0 point, 1 spot
    vec4 spot;             // x: cos(outer angle), y: 1 / (cos(inner) - cos(outer)), z: first shadow tile + 1 (0: none)
};

struct ObjectData
{
    mat4 model;
    mat4 normal;           // inverse-transpose of model
    vec4 color;            // base colour, sRGB + alpha
    vec4 emissive;         // rgb: sRGB colour, a: strength
    vec4 surface;          // x: metallic, y: roughness, z: normal scale, w: occlusion strength
    uvec4 textures0;       // x: base colour, y: sampler, z: normal (0 = none), w: metallic-roughness
    uvec4 textures1;       // x: occlusion, y: emissive, z: alpha mode (0 opaque, 1 mask, 2 blend) | 0x100 double-sided, w: cutoff (float bits)
};

TNG_BUFFER_ARRAY(FrameData, tngFrame);
TNG_BUFFER_ARRAY(ObjectData, tngObjects);
TNG_BUFFER_ARRAY(LightData, tngLights);
TNG_BUFFER_ARRAY(ShadowTile, tngShadowTiles);

// The light-space matrix of a shadow pass: a sun cascade (0-3) or a spot / point map (4 + tile).
mat4 ShadowPassMatrix(FrameData frame, uint pass)
{
    if (pass < 4u)
        return frame.shadowMatrices[pass];
    return tngShadowTiles[frame.localShadows.y].items[pass - 4u].viewProjection;
}

layout(push_constant) uniform PushConstants
{
    uint frameBuffer;
    uint objectBuffer;
    uint objectIndex;
    uint cascade;          // shadow pass only
} pc;

#endif
