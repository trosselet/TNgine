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
    uvec4 lights;          // x: light buffer, y: light count, z: light grid (LightClusters)
    mat4 inverseViewProjection;
    vec4 skyTop;           // rgb sRGB, a: intensity
    vec4 skyHorizon;       // rgb sRGB, a: sun on / off
    vec4 skyGround;        // rgb sRGB, a: cos(sun radius)
    vec4 fog;              // rgb sRGB, a: density (0: none)
    vec4 fogParams;        // x: start distance, y: sun intensity, z: seconds (wind), w: frame number (noise)
    uvec4 localShadows;    // x: spot / point shadow atlas (0 = none), y: tile buffer, z: tiles per row, w: texels per tile
    uvec4 sky;             // x: sky light buffer (SkyLighting), y: sky image (0 = gradient), z: its blurred levels, w: sampler
    vec4 skyParams;        // x: reflection intensity, y: cos, z: sin of the image's turn, w: last blurred level
    vec4 clusters;         // light grid: xy: columns and rows per pixel, z: slices per doubling of depth, w: first slice's end
    mat4 steadyViewProjection;     // viewProjection without the temporal anti-aliasing's jitter
    mat4 previousViewProjection;   // the previous frame's (without jitter)
    uvec4 reflections;             // the previous frame: x: picture (0: no reflections of the scene), y: depth, z: point, w: linear sampler
    vec4 reflectionParams;         // x, y: distance = y / (depth - x), z: the rays' length in metres
    uvec4 debug;                   // x: view mode (SceneViewMode; 0: lit), y: 1 = cheaper sun shadow filter
    uvec4 probes;                  // x: reflection probe buffer, y: probes, z: sampler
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
    uvec4 skin;            // x: skin vertex buffer, y: joint matrix buffer, z: first joint matrix, w: 1 = skinned (4 joints a vertex), 3 = with 8;
                           // foliage (w: 2): x: sway in metres, y: view distance, z: 1 / mesh height (float bits)
    uvec4 terrain;         // painted ground: x: paint map, y: layer buffer, z: first layer, w: layers (0: none)
    uvec4 morph;           // x: morph target buffer, y: weight buffer, z: first weight, w: weights (0: none)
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

struct MorphWeight
{
    uint offset;           // where the target's vertices start in its buffer
    float weight;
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
TNG_BUFFER_ARRAY(vec4, tngSky);
TNG_BUFFER_ARRAY(vec4, tngMorphs);
TNG_BUFFER_ARRAY(MorphWeight, tngMorphWeights);
TNG_BUFFER_ARRAY(uint, tngLightGrid);

struct ReflectionProbe
{
    vec4 boxMin;           // w: blend distance
    vec4 boxMax;           // w: intensity
    vec4 center;           // xyz: where it was captured, w: its last blurred level
    uvec4 texture;         // x: its blurred panorama
};
TNG_BUFFER_ARRAY(ReflectionProbe, tngProbes);

// A world direction in the sky image's own frame (it can be turned around Y).
vec3 SkyImageDirection(FrameData frame, vec3 d)
{
    return vec3(frame.skyParams.y * d.x + frame.skyParams.z * d.z, d.y, -frame.skyParams.z * d.x + frame.skyParams.y * d.z);
}

// Where a direction falls in the sky image (SkyLighting::PanoramaUV).
vec2 SkyImageUV(FrameData frame, vec3 direction)
{
    vec3 d = SkyImageDirection(frame, direction);
    return vec2(atan(d.x, -d.z) / 6.2831853 + 0.5, acos(clamp(d.y, -1.0, 1.0)) / 3.14159265);
}

// A skinned vertex's deformation (mesh space -> posed mesh space): its joints' matrices blended
// by its weights. Identity for meshes without a skin.
mat4 SkinMatrix(ObjectData object, uint vertexIndex)
{
    if (object.skin.w != 1u && object.skin.w != 3u)
        return mat4(1.0);
    uint perVertex = object.skin.w == 3u ? 2u : 1u;
    mat4 result = mat4(0.0);
    for (uint set = 0u; set < perVertex; ++set)
    {
        SkinVertex skin = tngSkin[object.skin.x].items[vertexIndex * perVertex + set];
        for (int i = 0; i < 4; ++i)
        {
            if (skin.weights[i] > 0.0)
                result += skin.weights[i] * tngJoints[object.skin.y].items[object.skin.z + skin.joints[i]].matrix;
        }
    }
    return result;
}

// How far the morph targets move a vertex (part 0: its position, 1: its normal).
vec3 MorphOffset(ObjectData object, uint vertexIndex, uint part)
{
    vec3 result = vec3(0.0);
    for (uint i = 0u; i < object.morph.w; ++i)
    {
        MorphWeight morph = tngMorphWeights[object.morph.y].items[object.morph.z + i];
        result += morph.weight * tngMorphs[object.morph.x].items[morph.offset + vertexIndex * 2u + part].xyz;
    }
    return result;
}

// A vertex in the world: skinned, or a plant bending in the wind and shrinking away with distance.
vec4 WorldPosition(FrameData frame, ObjectData object, uint vertexIndex, vec3 position)
{
    position += MorphOffset(object, vertexIndex, 0u);
    if (object.skin.w != 2u)
        return object.model * (SkinMatrix(object, vertexIndex) * vec4(position, 1.0));
    vec3 root = object.model[3].xyz;
    vec3 world = (object.model * vec4(position, 1.0)).xyz;
    float reach = uintBitsToFloat(object.skin.y);
    float size = 1.0 - smoothstep(reach * 0.75, reach, distance(frame.cameraPosition.xyz, root));
    world = root + (world - root) * size;
    // Gusts crossing the field, the top moving more than the foot.
    float height = clamp(position.y * uintBitsToFloat(object.skin.z), 0.0, 1.0);
    float time = frame.fogParams.z;
    float phase = root.x * 0.31 + root.z * 0.23;
    float gust = sin(time * 1.3 - phase) * 0.6 + sin(time * 2.9 - phase * 2.7) * 0.25 + sin(time * 5.3 + root.x * 3.1 + root.z * 1.7) * 0.15;
    float bend = uintBitsToFloat(object.skin.x) * height * height * (gust + 0.35) * size;
    world.xz += vec2(0.83, 0.56) * bend;
    return vec4(world, 1.0);
}

// The light-space matrix of a shadow pass: a sun cascade (0-3) or a spot / point map (4 + tile).
mat4 ShadowPassMatrix(FrameData frame, uint pass)
{
    if (pass < 4u)
        return frame.shadowMatrices[pass];
    return tngShadowTiles[frame.localShadows.y].items[pass - 4u].viewProjection;
}

// View modes (SceneViewMode): what the editor's view shows instead of the lit scene.
const uint VIEW_LIT = 0u, VIEW_UNLIT = 1u, VIEW_WIREFRAME = 2u, VIEW_LIGHTING_ONLY = 3u, VIEW_BASE_COLOR = 4u, VIEW_NORMALS = 5u,
    VIEW_ROUGHNESS = 6u, VIEW_METALLIC = 7u, VIEW_OCCLUSION = 8u, VIEW_LIGHT_COMPLEXITY = 9u, VIEW_OVERDRAW = 10u, VIEW_CASCADES = 11u;

// A count as a colour, cold to hot: black, blue, cyan, green, yellow, red, white (0..1).
vec3 Heat(float t)
{
    const vec3 ramp[7] = vec3[7](vec3(0.0, 0.0, 0.0), vec3(0.0, 0.1, 0.6), vec3(0.0, 0.6, 0.8), vec3(0.1, 0.8, 0.1),
        vec3(0.95, 0.85, 0.0), vec3(0.95, 0.1, 0.0), vec3(1.0, 1.0, 1.0));
    float x = clamp(t, 0.0, 1.0) * 6.0;
    int i = min(int(x), 5);
    return mix(ramp[i], ramp[i + 1], x - float(i));
}

// A colour as it should be seen on screen (the target re-encodes to sRGB).
vec3 Shown(vec3 display)
{
    return SrgbToLinear(clamp(display, 0.0, 1.0));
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
