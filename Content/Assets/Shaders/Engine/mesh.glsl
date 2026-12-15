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
    uvec4 skin;            // x: skin vertex buffer, y: joint matrix buffer, z: first joint matrix, w: 1 = skinned
    uvec4 terrain;         // painted ground: x: paint map, y: layer buffer, z: first layer, w: layers (0: none)
};

struct TerrainLayer
{
    vec4 color;            // rgb: sRGB, a: roughness
    vec4 params;           // x: texture (uint bits), y: layer UV per mesh UV, z: paint map UV per mesh UV, w: metres per mesh UV
};

struct SkinVertex
{
    uvec4 joints;
    vec4 weights;
};

struct JointMatrix
{
    mat4 matrix;
};

TNG_BUFFER_ARRAY(FrameData, tngFrame);
TNG_BUFFER_ARRAY(ObjectData, tngObjects);
TNG_BUFFER_ARRAY(LightData, tngLights);
TNG_BUFFER_ARRAY(TerrainLayer, tngTerrainLayers);
TNG_BUFFER_ARRAY(ShadowTile, tngShadowTiles);
TNG_BUFFER_ARRAY(SkinVertex, tngSkin);
TNG_BUFFER_ARRAY(JointMatrix, tngJoints);

// A skinned vertex's deformation (mesh space -> posed mesh space): its joints' matrices blended
// by its weights. Identity for meshes without a skin.
mat4 SkinMatrix(ObjectData object, uint vertexIndex)
{
    if (object.skin.w == 0u)
        return mat4(1.0);
    SkinVertex skin = tngSkin[object.skin.x].items[vertexIndex];
    mat4 result = mat4(0.0);
    for (int i = 0; i < 4; ++i)
    {
        if (skin.weights[i] > 0.0)
            result += skin.weights[i] * tngJoints[object.skin.y].items[object.skin.z + skin.joints[i]].matrix;
    }
    return result;
}

// The light-space matrix of a shadow pass: a sun cascade (0-3) or a spot / point map (4 + tile).
mat4 ShadowPassMatrix(FrameData frame, uint pass)
{
    if (pass < 4u)
        return frame.shadowMatrices[pass];
    return tngShadowTiles[frame.localShadows.y].items[pass - 4u].viewProjection;
}

#ifndef TNGINE_OWN_PUSH_CONSTANTS   // passes with their own (ambient occlusion) define it first
layout(push_constant) uniform PushConstants
{
    uint frameBuffer;
    uint objectBuffer;
    uint objectIndex;
    uint cascade;          // shadow pass only
} pc;
#endif

#endif
