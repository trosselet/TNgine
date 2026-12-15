#version 450

// Scene shading: metallic-roughness PBR (glTF 2.0 model).
//   direct:  one directional light (cascaded shadows) + point and spot lights,
//            GGX specular + Lambert diffuse
//   ambient: sky / ground hemisphere, with an analytic split-sum approximation for reflections
// Hot reloadable: tweak the lighting while the game runs.

#include "mesh.glsl"
#include "lighting.glsl"

layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;
layout(location = 3) flat in uint inObject;

layout(location = 0) out vec4 outColor;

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
