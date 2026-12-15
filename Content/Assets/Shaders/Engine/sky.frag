#version 450

// Procedural sky (SceneEnvironment): a gradient from the ground colour through the horizon to the
// top, a sun disc with a soft halo where the directional light comes from, fog at the horizon.
// Or an image all around (SkyImage).
// Drawn first in the HDR pass, behind everything (no depth).

#include "mesh.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 0) out vec4 outColor;

void main()
{
    FrameData frame = tngFrame[pc.frameBuffer].items[0];

    // The view ray through this pixel (reversed: uv row 0 is the top, NDC Y up).
    vec2 ndc = vec2(inUV.x * 2.0 - 1.0, 1.0 - inUV.y * 2.0);
    vec4 farPoint = frame.inverseViewProjection * vec4(ndc, 1.0, 1.0);
    vec3 direction = normalize(farPoint.xyz / farPoint.w - frame.cameraPosition.xyz);

    vec3 top = SrgbToLinear(frame.skyTop.rgb);
    vec3 horizon = SrgbToLinear(frame.skyHorizon.rgb);
    vec3 ground = SrgbToLinear(frame.skyGround.rgb);
    float y = direction.y;
    vec3 color = y >= 0.0 ? mix(horizon, top, pow(y, 0.45)) : mix(horizon, ground, pow(min(-y * 3.0, 1.0), 0.6));
    if (frame.sky.y != 0u)
        color = SampleTextureLod(frame.sky.y, frame.sky.w, SkyImageUV(frame, direction), 0.0).rgb;
    color *= frame.skyTop.a;

    // The sun: a sharp disc and a wide glow around it.
    if (frame.skyHorizon.a > 0.5)
    {
        vec3 toSun = normalize(-frame.lightDirection.xyz);
        float cosAngle = dot(direction, toSun);
        vec3 sunColor = frame.lightColor.rgb * frame.fogParams.y;
        float disc = smoothstep(frame.skyGround.a - 0.00004, frame.skyGround.a + 0.00004, cosAngle);
        float halo = pow(max(cosAngle, 0.0), 300.0) * 0.08 + pow(max(cosAngle, 0.0), 12.0) * 0.06;
        color += sunColor * (disc + halo) * step(-0.05, y);
    }

    // Fog thickens the horizon too, so far objects and the sky meet.
    if (frame.fog.a > 0.0)
    {
        float band = 1.0 - smoothstep(0.0, 0.25, abs(y));
        color = mix(color, SrgbToLinear(frame.fog.rgb), band * clamp(frame.fog.a * 20.0, 0.0, 0.9));
    }
    outColor = vec4(color, 1.0);
}
