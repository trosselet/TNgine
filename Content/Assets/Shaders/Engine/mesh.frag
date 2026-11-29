#version 450

// Scene shading: Lambert diffuse + Blinn-Phong highlight + hemispheric ambient.
// Hot reloadable: tweak the lighting while the game runs.

#include "mesh.glsl"

layout(location = 0) in vec3 inWorldPosition;
layout(location = 1) in vec3 inNormal;
layout(location = 2) in vec2 inUV;

layout(location = 0) out vec4 outColor;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];
    ObjectData object = tngObjects[pc.objectBuffer].items[pc.objectIndex];

    vec4 albedo = vec4(SrgbToLinear(object.color.rgb), object.color.a);
    albedo *= SampleTexture(object.material.x, object.material.y, inUV);

    vec3 N = normalize(inNormal);
    vec3 L = normalize(-frame.lightDirection.xyz);
    vec3 V = normalize(frame.cameraPosition.xyz - inWorldPosition);
    vec3 H = normalize(L + V);

    vec3 lightColor = frame.lightColor.rgb * frame.lightDirection.w;
    float diffuse = max(dot(N, L), 0.0);
    float specular = pow(max(dot(N, H), 0.0), 48.0) * 0.25 * step(0.0, dot(N, L));

    // Sky above, ground bounce below.
    float hemisphere = N.y * 0.5 + 0.5;
    vec3 ambient = mix(vec3(0.35, 0.32, 0.30), vec3(0.55, 0.65, 0.80), hemisphere) * frame.lightColor.a;

    vec3 color = albedo.rgb * (ambient + lightColor * diffuse) + lightColor * specular;
    outColor = vec4(color, albedo.a);
}
