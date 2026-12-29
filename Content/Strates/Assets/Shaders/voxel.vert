#version 450
#include "frame.glsl"

// Game/Render/SectionMesh.h (VoxelVertex)
layout(location = 0) in uvec2 inPlaceSurface;
layout(location = 1) in uint inLight;

layout(location = 0) out vec2 outUV;
layout(location = 1) out vec3 outLight;
layout(location = 2) out vec4 outFog;        // rgb: colour, a: amount
layout(location = 3) out vec3 outView;       // from the eye
layout(location = 4) out vec3 outShine;      // the light of what shines by itself
layout(location = 5) flat out vec3 outTint;  // the colour of the plants

const vec3 normals[6] = vec3[](vec3(1, 0, 0), vec3(-1, 0, 0), vec3(0, 1, 0), vec3(0, -1, 0), vec3(0, 0, 1), vec3(0, 0, -1));

void main()
{
    uint place = inPlaceSurface.x, surface = inPlaceSurface.y;
    vec3 local = vec3(place & 1023u, (place >> 10) & 1023u, (place >> 20) & 1023u) / 16.0;
    float shade = float(place >> 30) / 3.0;
    uint tile = surface & 1023u;
    vec2 uv = vec2((surface >> 10) & 31u, (surface >> 15) & 31u) / 16.0;
    vec3 normal = normals[min((surface >> 20) & 7u, 5u)];
    uint flags = (surface >> 23) & 15u;

    vec3 position = pc.origin.xyz + local;
    vec3 world = position + frame.eye.xyz;
    float time = frame.eye.w;
    if ((flags & 1u) != 0u)   // plants in the wind
        position.xz += vec2(sin(time * 1.7 + world.x * 0.6 + world.z * 0.3), cos(time * 1.3 + world.z * 0.7)) * 0.07;
    if ((flags & 2u) != 0u)   // the surface of the water
        position.y += (sin(time * 1.4 + world.x * 0.9) + sin(time * 1.1 + world.z * 1.1 + world.x * 0.4)) * 0.035;

    // ---- Light ----
    float sky = float(inLight & 255u) / 255.0, glow = float((inLight >> 8) & 255u) / 255.0;
    sky = sky * sky * (0.35 + 0.65 * sky);
    glow = glow * glow;
    float facing = max(dot(normal, frame.sunDirection.xyz), 0.0);
    float side = 0.80 + 0.20 * normal.y - 0.07 * abs(normal.x);   // each side its own tone, even in the shade
    vec3 light = frame.skyLight.rgb * sky * side;
    light += frame.sunLight.rgb * facing * smoothstep(0.55, 1.0, sky);
    light += vec3(1.35, 0.82, 0.46) * glow;
    light += vec3(0.010, 0.011, 0.018) + vec3(0.62, 0.34, 0.30) * side * frame.horizon.w;
    light *= mix(0.42, 1.0, shade);

    vec3 tint = vec3((inLight >> 16) & 31u, (inLight >> 21) & 63u, (inLight >> 27) & 31u) / vec3(31.0, 63.0, 31.0);
    outLight = light;
    outTint = tint * tint;   // a picked colour (sRGB), close enough to linear squared
    outShine = (flags & 4u) != 0u ? 1.05 * tint * tint : vec3(0.0);

    // Inside the tile, enough for its smallest levels: its neighbours in the texture never show.
    const float inset = 0.2 / 32.0;
    outUV = (vec2(tile % 16u, tile / 16u) + clamp(uv, inset, 1.0 - inset)) / 16.0;

    float distance = length(position.xz) * 0.8 + length(position) * 0.2;
    float amount = clamp((distance - frame.sunLight.w) / (frame.skyLight.w - frame.sunLight.w), 0.0, 1.0);
    outFog = vec4(SkyColor(normalize(vec3(position.x, max(position.y, 0.0) * 0.3, position.z))), amount * amount * (3.0 - 2.0 * amount));
    outView = position;
    gl_Position = frame.viewProjection * vec4(position, 1.0);
}
