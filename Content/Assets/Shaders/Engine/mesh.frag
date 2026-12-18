#version 450

// Scene shading: metallic-roughness PBR (glTF 2.0 model).
//   direct:  one directional light (cascaded shadows) + point and spot lights,
//            GGX specular + Lambert diffuse
//   ambient: the sky (gradient or image) blurred by roughness, with an analytic split-sum fit
// Hot reloadable: tweak the lighting while the game runs.

#include "mesh.glsl"
#include "lighting.glsl"
#include "reflections.glsl"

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

    uint view = frame.debug.x;
    if (view == VIEW_OVERDRAW)
    {
        outColor = vec4(1.0, 0.0, 0.0, 1.0);   // one more layer here (added up, then shown as heat)
        return;
    }
    if (view == VIEW_WIREFRAME)
    {
        // A colour per object, bright on the dark.
        uint h = inObject * 2654435761u;
        vec3 hue = vec3(float(h & 255u), float((h >> 8) & 255u), float((h >> 16) & 255u)) / 255.0;
        outColor = vec4(Shown(mix(vec3(0.55), hue, 0.6) + 0.25), 1.0);
        return;
    }
    if (view == VIEW_BASE_COLOR) { outColor = vec4(baseColor.rgb, 1.0); return; }
    if (view == VIEW_ROUGHNESS) { outColor = vec4(Shown(vec3(roughness)), 1.0); return; }
    if (view == VIEW_METALLIC) { outColor = vec4(Shown(vec3(metallic)), 1.0); return; }
    if (view == VIEW_OCCLUSION) { outColor = vec4(Shown(vec3(occlusion)), 1.0); return; }   // (the ambient occlusion of the picture is put on after)
    if (view == VIEW_UNLIT) { outColor = vec4(baseColor.rgb + emissive, alphaMode == 2u ? clamp(baseColor.a, 0.0, 1.0) : 1.0); return; }
    if (view == VIEW_LIGHTING_ONLY)
    {
        baseColor.rgb = vec3(1.0);   // every surface white: only the light shows
        metallic = 0.0;
        emissive = vec3(0.0);
    }

    vec3 N = normalize(inNormal);
    bool showNormals = view == VIEW_NORMALS;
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

    if (showNormals)
    {
        outColor = vec4(Shown(N * 0.5 + 0.5), 1.0);   // world normals: x red, y green, z blue
        return;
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

    // ---- Point and spot lights: those that reach this part of the view ----
    uint cell = frame.lights.y > 0u ? LightCell(frame, inWorldPosition) : 0u;
    if (view == VIEW_LIGHT_COMPLEXITY)
    {
        // What it costs: every light of its cell is looked at, the sun too (more with its shadow).
        float lights = float(cell & 0xFFFu) + (frame.lightDirection.w > 0.0 ? (frame.shadow.x != 0u ? 2.0 : 1.0) : 0.0);
        outColor = vec4(Shown(Heat(lights / 16.0)), 1.0);
        return;
    }
    for (uint i = 0u; i < (cell & 0xFFFu); ++i)
    {
        LightData light = tngLights[frame.lights.x].items[tngLightGrid[frame.lights.z].items[(cell >> 12) + i]];
        vec3 toLight;
        float attenuation = LightAttenuation(light, inWorldPosition, toLight);
        if (attenuation > 0.0)
        {
            float lightShadow = LocalShadowFactor(frame, light, inWorldPosition, geometricNormal, toLight);
            direct += SurfaceResponse(N, V, toLight, diffuseColor, F0, a) * light.color.rgb * (light.color.a * attenuation * lightShadow);
        }
    }

    // ---- The sky's light (SkyLighting): diffuse from all of it, and its reflection ----
    vec3 irradiance = SkyIrradiance(frame, N) * frame.lightColor.a;
    vec3 R = reflect(-V, N);
    vec3 reflection = SkyReflection(frame, R, roughness, shadow);
    if (frame.probes.y > 0u)
    {
        vec4 baked = ProbeReflection(frame, inWorldPosition, R, roughness);
        reflection = mix(reflection, baked.rgb, baked.a);
    }
    vec4 seen = dot(R, geometricNormal) > 0.0 ? ScreenReflection(frame, inWorldPosition, geometricNormal, R, roughness) : vec4(0.0);
    reflection = mix(reflection, seen.rgb, seen.a) * frame.skyParams.x;
    // Light bouncing several times between the bumps of a rough surface: metals keep their brightness.
    float single = EnvBRDFApprox(vec3(1.0), roughness, NoV).x;
    vec3 specular = EnvBRDFApprox(F0, roughness, NoV) * (1.0 + F0 * (1.0 / clamp(single, 0.1, 1.0) - 1.0));
    vec3 ambient = (diffuseColor * irradiance + reflection * specular) * occlusion;

    vec3 color = direct + ambient + emissive;

    if (view == VIEW_CASCADES)
    {
        // The sun's shadow cascades over the lit scene: red, green, blue, yellow; past them grey.
        const vec3 tints[5] = vec3[5](vec3(1.0, 0.25, 0.25), vec3(0.3, 1.0, 0.3), vec3(0.35, 0.5, 1.0), vec3(1.0, 0.9, 0.2), vec3(0.5));
        uint cascade = min(ShadowCascade(frame, inWorldPosition), 4u);
        outColor = vec4(Shown(tints[cascade] * (0.35 + 0.65 * clamp(dot(color, vec3(0.2126, 0.7152, 0.0722)) * 2.0, 0.0, 1.0))), 1.0);
        return;
    }

    // Distance fog: far surfaces fade into the fog colour.
    if (frame.fog.a > 0.0)
    {
        float distanceToCamera = length(inWorldPosition - frame.cameraPosition.xyz);
        float amount = 1.0 - exp(-frame.fog.a * max(distanceToCamera - frame.fogParams.x, 0.0));
        color = mix(color, SrgbToLinear(frame.fog.rgb), clamp(amount, 0.0, 1.0));
    }
    outColor = vec4(color, alphaMode == 2u ? clamp(baseColor.a, 0.0, 1.0) : 1.0);
}
