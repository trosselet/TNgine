// Lighting shared by the surface shaders (mesh.frag, water.frag): the GGX model, shadows, light
// falloff, the sky's colour, noise. Fragment shaders only (screen-space derivatives).

#ifndef TNGINE_LIGHTING_GLSL
#define TNGINE_LIGHTING_GLSL

#include "mesh.glsl"

const float PI = 3.14159265359;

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

// The light grid's cell of this pixel: (start of its list << 12) | count. Must match LightClusters.h.
uint LightCell(FrameData frame, vec3 position)
{
    const uvec3 size = uvec3(24u, 14u, 24u);
    uvec2 tile = min(uvec2(gl_FragCoord.xy * frame.clusters.xy), size.xy - 1u);
    float depth = dot(position - frame.cameraPosition.xyz, frame.cameraForward.xyz);
    uint slice = depth > frame.clusters.w ? min(1u + uint(log2(depth / frame.clusters.w) * frame.clusters.z), size.z - 1u) : 0u;
    return tngLightGrid[frame.lights.z].items[(slice * size.y + tile.y) * size.x + tile.x];
}

// Cascaded shadow lookup: 1 = lit, 0 = in shadow. The cascades sit in a 2x2 atlas.
// The cascade of the sun's shadow a point falls in (its number: 0 the nearest; cascades: none).
uint ShadowCascade(FrameData frame, vec3 position)
{
    float depth = dot(position - frame.cameraPosition.xyz, frame.cameraForward.xyz);
    for (uint i = 0u; i < frame.shadow.z; ++i)
        if (depth <= frame.cascadeSplits[i])
            return i;
    return frame.shadow.z;
}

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
        if (frame.debug.y != 0u)
        {
            // 2x2 taps (SceneRenderSettings::SoftShadows off).
            for (int y = 0; y < 2; ++y)
                for (int x = 0; x < 2; ++x)
                    lit += SampleShadow(frame.shadow.x, frame.shadow.y, vec3(uv + (vec2(x, y) - 0.5) * texel, clip.z));
            lit *= 0.25;
        }
        else
        {
            for (int y = -1; y <= 1; ++y)
                for (int x = -1; x <= 1; ++x)
                    lit += SampleShadow(frame.shadow.x, frame.shadow.y, vec3(uv + vec2(x, y) * texel, clip.z));
            lit /= 9.0;
        }

        // Fade out towards the shadow distance instead of a hard edge.
        float distanceFade = smoothstep(0.85, 1.0, depth / frame.cascadeSplits[cascades - 1u]);
        return mix(lit, 1.0, distanceFade);
    }
    return 1.0;
}

// Spot / point light shadow: 1 = lit, 0 = in shadow. A spot has one map, a point light six
// (cube faces +X -X +Y -Y +Z -Z), each a tile of the local atlas.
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

// ---- Image-based lighting: the sky, blurred beforehand (must match SkyLighting.h) ----

const uint SKY_ELEVATIONS = 64u;
const uint SKY_ROUGHNESS_LEVELS = 8u;

// The gradient sky's table: a row per roughness, then one of diffuse light.
vec3 SkyRow(FrameData frame, uint row, float y)
{
    float x = (sign(y) * sqrt(min(abs(y), 1.0)) * 0.5 + 0.5) * float(SKY_ELEVATIONS - 1u);
    uint i = min(uint(x), SKY_ELEVATIONS - 2u);
    uint first = row * SKY_ELEVATIONS + i;
    return mix(tngSky[frame.sky.x].items[first].rgb, tngSky[frame.sky.x].items[first + 1u].rgb, x - float(i));
}

// Diffuse light of the whole sky on a surface facing N.
vec3 SkyIrradiance(FrameData frame, vec3 N)
{
    if (frame.sky.x == 0u)
        return vec3(0.0);
    if (frame.sky.y == 0u)
        return SkyRow(frame, SKY_ROUGHNESS_LEVELS, N.y);
    vec3 d = SkyImageDirection(frame, N);
    float basis[9] = float[9](0.282095, 0.488603 * d.y, 0.488603 * d.z, 0.488603 * d.x, 1.092548 * d.x * d.y, 1.092548 * d.y * d.z,
        0.315392 * (3.0 * d.z * d.z - 1.0), 1.092548 * d.x * d.z, 0.546274 * (d.x * d.x - d.y * d.y));
    vec3 sum = vec3(0.0);
    for (uint i = 0u; i < 9u; ++i)
        sum += tngSky[frame.sky.x].items[(SKY_ROUGHNESS_LEVELS + 1u) * SKY_ELEVATIONS + i].rgb * basis[i];
    return max(sum, vec3(0.0)) * frame.skyTop.a;
}

// What a surface of this roughness reflects of the sky along R. shadow: of the sun, whose glow
// is part of the gradient sky (its disc is the directional light's own highlight).
vec3 SkyReflection(FrameData frame, vec3 R, float roughness, float shadow)
{
    if (frame.sky.x == 0u)
        return vec3(0.0);
    if (frame.sky.y != 0u)
        return SampleTextureLod(frame.sky.z, frame.sky.w, SkyImageUV(frame, R), roughness * frame.skyParams.w).rgb * frame.skyTop.a;
    float level = roughness * float(SKY_ROUGHNESS_LEVELS - 1u);
    uint row = min(uint(level), SKY_ROUGHNESS_LEVELS - 2u);
    vec3 color = mix(SkyRow(frame, row, R.y), SkyRow(frame, row + 1u, R.y), level - float(row));
    if (frame.skyHorizon.a > 0.5)
    {
        // The halo of sky.frag, wider and fainter on rough surfaces.
        float a = max(roughness * roughness, 0.02);
        float lobe = max(2.0 / (a * a) - 2.0, 0.01);
        float cosAngle = max(dot(R, normalize(-frame.lightDirection.xyz)), 1e-4);
        vec2 n = vec2(300.0, 12.0) * lobe / (vec2(300.0, 12.0) + lobe);
        vec2 halo = vec2(0.08, 0.06) * (n + 1.0) / vec2(301.0, 13.0) * vec2(pow(cosAngle, n.x), pow(cosAngle, n.y));
        color += frame.lightColor.rgb * frame.fogParams.y * (halo.x + halo.y) * shadow;
    }
    return color;
}

#endif
