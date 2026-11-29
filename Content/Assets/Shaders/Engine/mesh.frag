#version 450

// Scene shading: metallic-roughness PBR (glTF 2.0 model).
//   direct:  one directional light, GGX specular + Lambert diffuse
//   ambient: sky / ground hemisphere, with an analytic split-sum approximation for reflections
// Hot reloadable: tweak the lighting while the game runs.

#include "mesh.glsl"

layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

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

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[pc.objectIndex];
    uint samplerIndex = object.textures0.y;

    // ---- Surface ----
    vec4 baseColor = vec4(SrgbToLinear(object.color.rgb), object.color.a);
    baseColor *= SampleTexture(object.textures0.x, samplerIndex, inUV);

    vec4 metalRough = SampleTexture(object.textures0.w, samplerIndex, inUV);
    float metallic = clamp(object.surface.x * metalRough.b, 0.0, 1.0);
    float roughness = clamp(object.surface.y * metalRough.g, 0.045, 1.0);
    float occlusion = mix(1.0, SampleTexture(object.textures1.x, samplerIndex, inUV).r, object.surface.w);
    vec3 emissive = SrgbToLinear(object.emissive.rgb) * object.emissive.a * SampleTexture(object.textures1.y, samplerIndex, inUV).rgb;

    vec3 N = normalize(inNormal);
    mat3 TBN = CotangentFrame(N, inWorldPosition, inUV);
    if (object.textures0.z != 0u)
    {
        vec3 t = SampleTexture(object.textures0.z, samplerIndex, inUV).xyz * 2.0 - 1.0;
        t.xy *= object.surface.z;
        N = normalize(TBN * t);
    }

    vec3 V = normalize(frame.cameraPosition.xyz - inWorldPosition);
    vec3 L = normalize(-frame.lightDirection.xyz);
    vec3 H = normalize(L + V);
    float NoV = max(dot(N, V), 1e-4);
    float NoL = max(dot(N, L), 0.0);
    float NoH = max(dot(N, H), 0.0);
    float VoH = max(dot(V, H), 0.0);

    vec3 diffuseColor = baseColor.rgb * (1.0 - metallic);
    vec3 F0 = mix(vec3(0.04), baseColor.rgb, metallic);
    float a = roughness * roughness;

    // ---- Direct light ----
    // Lights are scaled so that a white Lambert surface facing them reflects their colour
    // (the 1/PI of the diffuse lobe is folded into the intensity).
    vec3 F = F_Schlick(F0, VoH);
    vec3 specular = D_GGX(NoH, a) * V_SmithGGXCorrelated(NoV, NoL, a) * F;
    vec3 lightColor = frame.lightColor.rgb * frame.lightDirection.w;
    vec3 direct = (diffuseColor * (1.0 - F) + PI * specular) * lightColor * NoL;

    // ---- Ambient: sky above, ground bounce below ----
    float ambientIntensity = frame.lightColor.a;
    vec3 irradiance = mix(GROUND_COLOR, SKY_COLOR, N.y * 0.5 + 0.5) * ambientIntensity;
    vec3 R = reflect(-V, N);
    vec3 sharpReflection = mix(GROUND_COLOR, SKY_COLOR, smoothstep(-0.2, 0.2, R.y)) * ambientIntensity;
    vec3 reflection = mix(sharpReflection, irradiance, roughness);   // rough surfaces see a blurred sky
    vec3 ambient = (diffuseColor * irradiance + reflection * EnvBRDFApprox(F0, roughness, NoV)) * occlusion;

    outColor = vec4(direct + ambient + emissive, baseColor.a);
}
