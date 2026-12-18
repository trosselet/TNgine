#version 450

// Water, over the solid scene: what is under it shows through, less and less with the length of
// water the eye looks through; the sky and the sun reflect on it, more at grazing angles; foam
// where it gets shallow. The depth test is done here (the scene's depth is read, not attached).
// Premultiplied output.

#include "water.glsl"
#include "lighting.glsl"
#include "reflections.glsl"

layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec2 inPlane;

layout(location = 0) out vec4 outColor;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    WaterData water = tngWater[pc.objectBuffer].items[pc.objectIndex];

    vec2 uv = gl_FragCoord.xy * water.target.xy;
    float sceneDepth = SampleTexture(water.scene.x, water.scene.y, uv).r;
    if (gl_FragCoord.z >= sceneDepth)
        discard;   // behind something solid
    vec4 under = frame.inverseViewProjection * vec4(uv.x * 2.0 - 1.0, 1.0 - uv.y * 2.0, sceneDepth, 1.0);
    vec3 bottom = under.xyz / under.w;

    // ---- The surface's slope: the waves, then small ripples drifting two ways ----
    float time = water.origin.w;
    float distanceToEye = distance(frame.cameraPosition.xyz, inWorldPosition);
    vec2 slope = Wave(water, inPlane).yz;
    float ripples = water.waves.w * (1.0 - smoothstep(25.0, 120.0, distanceToEye) * 0.8);   // (they would only shimmer far away)
    if (ripples > 0.0)
    {
        const float e = 0.08;
        vec2 a = inPlane * 1.1 + vec2(time * 0.35, time * 0.22), b = inPlane * 2.3 - vec2(time * 0.28, time * 0.41);
        float h = Fbm(a) + 0.5 * Fbm(b);
        slope += ripples * 0.5 * vec2(Fbm(a + vec2(e, 0)) + 0.5 * Fbm(b + vec2(e, 0)) - h, Fbm(a + vec2(0, e)) + 0.5 * Fbm(b + vec2(0, e)) - h) / e;
    }
    float c = water.placement.x, s = water.placement.y;
    vec3 N = normalize(vec3(-(c * slope.x + s * slope.y), 1.0, -(-s * slope.x + c * slope.y)));
    vec3 V = normalize(frame.cameraPosition.xyz - inWorldPosition);
    bool below = dot(N, V) < 0.0 && frame.cameraPosition.y < inWorldPosition.y;
    if (below)
        N = -N;
    float NoV = max(dot(N, V), 0.02);

    // ---- Light ----
    vec3 L = normalize(-frame.lightDirection.xyz);
    float shadow = ShadowFactor(frame, inWorldPosition, vec3(0.0, 1.0, 0.0), L);
    vec3 sun = frame.lightColor.rgb * frame.lightDirection.w * shadow;
    float ambient = frame.lightColor.a * frame.skyTop.a;

    // ---- Through the water ----
    float depthBelow = max(inWorldPosition.y - bottom.y, 0.0);
    float through = below ? 0.0 : distance(bottom, inWorldPosition);
    float clear = exp(-through / max(water.shallow.a, 0.01));
    vec3 body = mix(SrgbToLinear(water.deep.rgb), SrgbToLinear(water.shallow.rgb), clear);
    body *= sun * (0.35 + 0.65 * max(L.y, 0.0)) + vec3(ambient);

    // ---- On the water ----
    float fresnel = 0.02 + 0.98 * pow(1.0 - NoV, 5.0);
    vec3 R = reflect(-V, N);
    R.y = abs(R.y);
    vec3 reflection = SkyReflection(frame, R, 0.08, shadow);
    if (frame.probes.y > 0u)
    {
        vec4 baked = ProbeReflection(frame, inWorldPosition, R, 0.08);
        reflection = mix(reflection, baked.rgb, baked.a);
    }
    if (!below)
    {
        // Small ripples bend the ray less than the light: the banks stay recognisable.
        vec3 calm = reflect(-V, normalize(N * vec3(0.5, 1.0, 0.5)));
        vec4 around = ScreenReflection(frame, inWorldPosition, vec3(0.0, 1.0, 0.0), normalize(vec3(calm.x, max(calm.y, 0.01), calm.z)), 0.05);
        reflection = mix(reflection, around.rgb, around.a);
    }
    float a = 0.018 + 0.0008 * min(distanceToEye, 60.0);   // the glint spreads with distance
    vec3 H = normalize(V + L);
    float NoL = max(dot(N, L), 0.0);
    vec3 glint = sun * min(D_GGX(max(dot(N, H), 0.0), sqrt(a)) * V_SmithGGXCorrelated(NoV, max(NoL, 1e-3), sqrt(a)) * NoL * (0.02 + 0.98 * pow(1.0 - max(dot(V, H), 0.0), 5.0)), 30.0);

    float seen = clear * (1.0 - fresnel);
    vec3 color = body * (1.0 - clear) * (1.0 - fresnel) + reflection * fresnel + glint;

    // Foam along the shore and around what stands in the water, in moving patches.
    float width = water.deep.a;
    if (width > 0.0 && !below)
    {
        float edge = 1.0 - clamp(depthBelow / width, 0.0, 1.0);
        float pattern = Fbm(inPlane * 2.6 + vec2(sin(time * 0.6), cos(time * 0.5)) * 0.6);
        float wash = 0.12 * sin(time * 1.4 + Fbm(inPlane * 0.35) * 12.0);
        // A thin line at the very edge, broken lace further out.
        float foam = max(smoothstep(0.72, 0.95, edge + wash), smoothstep(0.35, 0.6, edge * 0.75 + wash) * smoothstep(0.5, 0.62, pattern));
        vec3 white = vec3(0.9) * (sun * max(L.y, 0.0) + vec3(ambient) * 1.4);
        color = mix(color, white, foam * 0.7);
        seen *= 1.0 - foam * 0.7;
    }

    float alpha = 1.0 - seen;
    if (frame.fog.a > 0.0)
    {
        float amount = clamp(1.0 - exp(-frame.fog.a * max(distanceToEye - frame.fogParams.x, 0.0)), 0.0, 1.0);
        color = mix(color, SrgbToLinear(frame.fog.rgb) * alpha, amount);
    }
    outColor = vec4(color, alpha);
}
