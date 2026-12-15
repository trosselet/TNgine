#version 450

// Scene shading: metallic-roughness PBR (glTF 2.0 model).
//   direct:  one directional light (cascaded shadows) + point and spot lights,
//            GGX specular + Lambert diffuse
//   ambient: sky / ground hemisphere, with an analytic split-sum approximation for reflections
// Hot reloadable: tweak the lighting while the game runs.

#include "mesh.glsl"

layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) flat in uint inObject;

layout(location = 0) out vec4 outColor;

const float PI = 3.14159265359;
const vec3 SKY_COLOR = vec3(0.55, 0.65, 0.80);
const vec3 GROUND_COLOR = vec3(0.35, 0.32, 0.30);

// Tangent frame from screen-space derivatives: normal maps work without vertex tangents.
// The bitangent points "up" in the image (decreasing V), the glTF / OpenGL convention.
mat3 CotangentFrame(vec3 N, vec3 p, vec2 uv)
{
    vec3 dp1 = dFdx(p);
    vec3 dp2 = dFdy(p);
    vec2 duv1 = dFdx(uv);
    vec2 duv2 = dFdy(uv);

    vec3 dp2perp = cross(dp2, N);
    vec3 dp1perp = cross(N, dp1);
    vec3 T = dp2perp * duv1.x + dp1perp * duv2.x;
    vec3 B = dp2perp * duv1.y + dp1perp * duv2.y;

    float scale = inversesqrt(max(max(dot(T, T), dot(B, B)), 1e-20));
    return mat3(T * scale, -B * scale, N);
}

float D_GGX(float NoH, float a)
{
    float a2 = a * a;
    float d = NoH * NoH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}

float V_SmithGGXCorrelated(float NoV, float NoL, float a)
{
    float a2 = a * a;
    float ggxL = NoV * sqrt(NoL * NoL * (1.0 - a2) + a2);
    float ggxV = NoL * sqrt(NoV * NoV * (1.0 - a2) + a2);
    return 0.5 / max(ggxL + ggxV, 1e-5);
}

vec3 F_Schlick(vec3 F0, float VoH)
{
    return F0 + (1.0 - F0) * pow(1.0 - VoH, 5.0);
}

// Karis, "Physically Based Shading on Mobile": fit of the pre-integrated environment BRDF.
vec3 EnvBRDFApprox(vec3 F0, float roughness, float NoV)
{
    const vec4 c0 = vec4(-1.0, -0.0275, -0.572, 0.022);
    const vec4 c1 = vec4(1.0, 0.0425, 1.04, -0.04);
    vec4 r = roughness * c0 + c1;
    float a004 = min(r.x * r.x, exp2(-9.28 * NoV)) * r.x + r.y;
    vec2 AB = vec2(-1.04, 1.04) * a004 + r.zw;
    return F0 * AB.x + AB.y;
}

// Light reflected towards V from a light of unit colour arriving along L.
// Lights are scaled so that a white Lambert surface facing them reflects their colour
// (the 1/PI of the diffuse lobe is folded into the intensity).
vec3 SurfaceResponse(vec3 N, vec3 V, vec3 L, vec3 diffuseColor, vec3 F0, float a)
{
    vec3 H = normalize(L + V);
    float NoV = max(dot(N, V), 1e-4);
    float NoL = max(dot(N, L), 0.0);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);
    vec3 F = F_Schlick(F0, VoH);
    vec3 specular = D_GGX(NoH, a) * V_SmithGGXCorrelated(NoV, NoL, a) * F;
    return (diffuseColor * (1.0 - F) + PI * specular) * NoL;
}

// Point / spot light falloff: inverse square, windowed to reach exactly 0 at the range.
float LightAttenuation(LightData light, vec3 position, out vec3 L)
{
    vec3 toLight = light.position.xyz - position;
    float distance2 = dot(toLight, toLight);
    float range = light.position.w;
    L = toLight * inversesqrt(max(distance2, 1e-8));

    float ratio2 = distance2 / (range * range);
    float window = clamp(1.0 - ratio2 * ratio2, 0.0, 1.0);
    float attenuation = window * window / (distance2 + 1.0);

    if (light.direction.w > 0.5)
    {
        float cone = clamp((dot(-L, light.direction.xyz) - light.spot.x) * light.spot.y, 0.0, 1.0);
        attenuation *= cone * cone;
    }
    return attenuation;
}

// Cascaded shadow lookup: 1 = lit, 0 = in shadow. The cascades sit in a 2x2 atlas.
float ShadowFactor(FrameData frame, vec3 position, vec3 geometricNormal, vec3 L)
{
    uint cascades = frame.shadow.z;
    if (frame.shadow.x == 0u || cascades == 0u)
        return 1.0;

    float depth = dot(position - frame.cameraPosition.xyz, frame.cameraForward.xyz);
    float texel = 1.0 / float(frame.shadow.w * 2u);          // atlas texel in UV
    float margin = 1.5 / float(frame.shadow.w);              // PCF footprint, in cascade UV

    for (uint i = 0u; i < cascades; ++i)
    {
        if (depth > frame.cascadeSplits[i])
            continue;

        // Normal offset: push the lookup off the surface by about a texel, more at grazing angles.
        float NoL = clamp(dot(geometricNormal, L), 0.0, 1.0);
        vec3 offsetPosition = position + geometricNormal * frame.cascadeTexels[i] * (1.5 - NoL);
        vec4 clip = frame.shadowMatrices[i] * vec4(offsetPosition, 1.0);
        vec2 local = vec2(clip.x * 0.5 + 0.5, 0.5 - clip.y * 0.5);   // viewport Y points down
        if (any(lessThan(local, vec2(margin))) || any(greaterThan(local, vec2(1.0 - margin))))
            continue;   // outside this cascade's map: try the next, larger one
        if (clip.z >= 1.0)
            return 1.0;

        vec2 uv = (local + vec2(float(i & 1u), float(i >> 1u))) * 0.5;

        // 3x3 taps of hardware PCF (each tap filters 2x2 comparisons): soft, stable edges.
        float lit = 0.0;
        for (int y = -1; y <= 1; ++y)
            for (int x = -1; x <= 1; ++x)
                lit += SampleShadow(frame.shadow.x, frame.shadow.y, vec3(uv + vec2(x, y) * texel, clip.z));
        lit /= 9.0;

        // Fade out towards the shadow distance instead of a hard edge.
        float distanceFade = smoothstep(0.85, 1.0, depth / frame.cascadeSplits[cascades - 1u]);
        return mix(lit, 1.0, distanceFade);
    }
    return 1.0;
}

// Spot / point light shadow: 1 = lit, 0 = in shadow. A spot has one map, a point light six
// (cube faces +X -X +Y -Y +Z -Z), each a tile of the 4x4 local atlas.
float LocalShadowFactor(FrameData frame, LightData light, vec3 position, vec3 geometricNormal, vec3 L)
{
    uint first = uint(light.spot.z + 0.5);
    if (first == 0u || frame.localShadows.x == 0u)
        return 1.0;
    uint tile = first - 1u;
    vec3 fromLight = position - light.position.xyz;
    if (light.direction.w < 0.5)
    {
        vec3 a = abs(fromLight);
        if (a.x >= a.y && a.x >= a.z) tile += fromLight.x > 0.0 ? 0u : 1u;
        else if (a.y >= a.z)          tile += fromLight.y > 0.0 ? 2u : 3u;
        else                          tile += fromLight.z > 0.0 ? 4u : 5u;
    }
    ShadowTile map = tngShadowTiles[frame.localShadows.y].items[tile];

    // Normal offset, by the size of a texel at this distance (more at grazing angles).
    float NoL = clamp(dot(geometricNormal, L), 0.0, 1.0);
    vec3 offsetPosition = position + geometricNormal * map.params.x * length(fromLight) * (1.5 - NoL);
    vec4 clip = map.viewProjection * vec4(offsetPosition, 1.0);
    if (clip.w <= 0.0)
        return 1.0;
    clip.xyz /= clip.w;
    if (clip.z >= 1.0 || clip.z <= 0.0)
        return 1.0;
    vec2 local = vec2(clip.x * 0.5 + 0.5, 0.5 - clip.y * 0.5);   // viewport Y points down
    if (any(lessThan(local, vec2(0.0))) || any(greaterThan(local, vec2(1.0))))
        return 1.0;

    float texels = float(frame.localShadows.w);
    float perRow = float(frame.localShadows.z);
    local = clamp(local, vec2(1.5 / texels), vec2(1.0 - 1.5 / texels));   // PCF stays inside its tile
    vec2 origin = vec2(float(tile % frame.localShadows.z), float(tile / frame.localShadows.z));
    vec2 uv = (origin + local) / perRow;
    float texel = 1.0 / (texels * perRow);
    float lit = 0.0;
    for (int y = 0; y < 2; ++y)
        for (int x = 0; x < 2; ++x)
            lit += SampleShadow(frame.localShadows.x, frame.shadow.y, vec3(uv + (vec2(x, y) - 0.5) * texel, clip.z));
    return lit * 0.25;
}

// Smooth noise in 0..1, a few octaves (breaks up painted ground).
float Hash(vec2 cell)
{
    // Integer hash: the same value from every neighbouring cell (a sin() one differs by rounding).
    uvec2 q = uvec2(ivec2(cell)) * uvec2(1597334673u, 3812015801u);
    uint n = (q.x ^ q.y) * 1597334673u;
    n ^= n >> 15;
    return float(n & 0xFFFFFFu) / 16777215.0;
}
float ValueNoise(vec2 p)
{
    vec2 i = floor(p), f = fract(p);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(Hash(i), Hash(i + vec2(1, 0)), f.x), mix(Hash(i + vec2(0, 1)), Hash(i + vec2(1, 1)), f.x), f.y);
}
float Fbm(vec2 p)
{
    return 0.55 * ValueNoise(p) + 0.3 * ValueNoise(p * 2.13 + 17.0) + 0.15 * ValueNoise(p * 4.31 + 41.0);
}

// Painted terrain: the layers over the base, by the paint map's weights. Noise makes their
// borders ragged (not a smooth airbrush) and varies the ground a little over large distances.
void PaintTerrain(ObjectData object, vec2 uv, inout vec3 color, inout float roughness)
{
    uint samplerIndex = object.textures0.y;
    vec4 params = tngTerrainLayers[object.terrain.y].items[object.terrain.z].params;
    vec2 metres = uv * params.w;
    vec4 weights = SampleTexture(object.terrain.x, samplerIndex, uv * params.z + 0.5);
    float ragged = Fbm(metres * 1.3) * 2.0 - 1.0;
    weights = clamp(weights + ragged * 2.5 * weights * (1.0 - weights), 0.0, 1.0);
    weights /= max(dot(weights, vec4(1.0)), 1.0);

    float base = 1.0 - dot(weights, vec4(1.0));
    vec3 mixed = color * base;
    float mixedRoughness = roughness * base;
    for (uint i = 0u; i < min(object.terrain.w, 4u); ++i)
    {
        TerrainLayer layer = tngTerrainLayers[object.terrain.y].items[object.terrain.z + i];
        vec3 texel = SampleTexture(floatBitsToUint(layer.params.x), samplerIndex, uv * layer.params.y).rgb;
        mixed += SrgbToLinear(layer.color.rgb) * texel * weights[i];
        mixedRoughness += layer.color.a * weights[i];
    }
    color = mixed * mix(0.8, 1.15, Fbm(metres * 0.12)) * mix(0.92, 1.08, ValueNoise(metres * 3.7));
    roughness = clamp(mixedRoughness, 0.045, 1.0);
}

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[inObject];
    uint samplerIndex = object.textures0.y;

    // ---- Surface ----
    vec4 baseColor = vec4(SrgbToLinear(object.color.rgb), object.color.a);
    baseColor *= SampleTexture(object.textures0.x, samplerIndex, inUV);
    uint alphaMode = object.textures1.z & 0xFFu;
    if (alphaMode == 1u && baseColor.a < uintBitsToFloat(object.textures1.w))
        discard;   // cut out

    vec4 metalRough = SampleTexture(object.textures0.w, samplerIndex, inUV);
    float metallic = clamp(object.surface.x * metalRough.b, 0.0, 1.0);
    float roughness = clamp(object.surface.y * metalRough.g, 0.045, 1.0);
    float occlusion = mix(1.0, SampleTexture(object.textures1.x, samplerIndex, inUV).r, object.surface.w);
    vec3 emissive = SrgbToLinear(object.emissive.rgb) * object.emissive.a * SampleTexture(object.textures1.y, samplerIndex, inUV).rgb;

    if (object.terrain.w != 0u)
        PaintTerrain(object, inUV, baseColor.rgb, roughness);

    vec3 N = normalize(inNormal);
    if ((object.textures1.z & 0x100u) != 0u && !gl_FrontFacing)
        N = -N;   // a double-sided surface seen from behind: lit on that side
    vec3 geometricNormal = N;
    mat3 TBN = CotangentFrame(N, inWorldPosition, inUV);
    if (object.textures0.z != 0u)
    {
        vec3 t = SampleTexture(object.textures0.z, samplerIndex, inUV).xyz * 2.0 - 1.0;
        t.xy *= object.surface.z;
        N = normalize(TBN * t);
    }

    vec3 V = normalize(frame.cameraPosition.xyz - inWorldPosition);
    vec3 L = normalize(-frame.lightDirection.xyz);
    float NoV = max(dot(N, V), 1e-4);

    vec3 diffuseColor = baseColor.rgb * (1.0 - metallic);
    vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic);
    float a = roughness * roughness;

    // ---- Sun ----
    vec3 lightColor = frame.lightColor.rgb * frame.lightDirection.w;
    float shadow = ShadowFactor(frame, inWorldPosition, geometricNormal, L);
    vec3 direct = SurfaceResponse(N, V, L, diffuseColor, F0, a) * lightColor * shadow;

    // ---- Point and spot lights ----
    for (uint i = 0u; i < frame.lights.y; ++i)
    {
        LightData light = tngLights[frame.lights.x].items[i];
        vec3 toLight;
        float attenuation = LightAttenuation(light, inWorldPosition, toLight);
        if (attenuation > 0.0)
        {
            float lightShadow = LocalShadowFactor(frame, light, inWorldPosition, geometricNormal, toLight);
            direct += SurfaceResponse(N, V, toLight, diffuseColor, F0, a) * light.color.rgb * (light.color.a * attenuation * lightShadow);
        }
    }

    // ---- Ambient: sky above, ground bounce below (tinted by the scene's sky colours, at the
    // usual brightness, times the sky intensity) ----
    float ambientIntensity = frame.lightColor.a;
    const vec3 luma = vec3(0.2126, 0.7152, 0.0722);
    vec3 skyTint = SrgbToLinear(mix(frame.skyHorizon.rgb, frame.skyTop.rgb, 0.4));
    vec3 groundTint = SrgbToLinear(frame.skyGround.rgb);
    vec3 skyAmbient = skyTint / max(dot(skyTint, luma), 1e-3) * dot(SKY_COLOR, luma) * frame.skyTop.a;
    vec3 groundAmbient = groundTint / max(dot(groundTint, luma), 1e-3) * dot(GROUND_COLOR, luma) * frame.skyTop.a;
    vec3 irradiance = mix(groundAmbient, skyAmbient, N.y * 0.5 + 0.5) * ambientIntensity;
    vec3 R = reflect(-V, N);
    vec3 sharpReflection = mix(groundAmbient, skyAmbient, smoothstep(-0.2, 0.2, R.y)) * ambientIntensity;
    vec3 reflection = mix(sharpReflection, irradiance, roughness);   // rough surfaces see a blurred sky
    vec3 ambient = (diffuseColor * irradiance + reflection * EnvBRDFApprox(F0, roughness, NoV)) * occlusion;

    vec3 color = direct + ambient + emissive;

    // Distance fog: far surfaces fade into the fog colour.
    if (frame.fog.a > 0.0)
    {
        float distanceToCamera = length(inWorldPosition - frame.cameraPosition.xyz);
        float amount = 1.0 - exp(-frame.fog.a * max(distanceToCamera - frame.fogParams.x, 0.0));
        color = mix(color, SrgbToLinear(frame.fog.rgb), clamp(amount, 0.0, 1.0));
    }
    outColor = vec4(color, alphaMode == 2u ? clamp(baseColor.a, 0.0, 1.0) : 1.0);
}
