#include "frame.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec3 inLight;
layout(location = 2) in vec4 inFog;
layout(location = 3) in vec3 inView;
layout(location = 4) in vec3 inShine;
layout(location = 5) flat in vec3 inTint;
layout(location = 0) out vec4 outColor;

void main()
{
    vec4 texel = texture(sampler2D(textures[pc.atlas], samplers[pc.tileSampler]), inUV);
#if defined(STRATES_CUTOUT)
    if (texel.a < 0.45) discard;
#endif
#if defined(STRATES_CUTOUT) || defined(STRATES_WATER)
    vec3 light = max(inLight * inTint, inShine);
#else
    // A little less than opaque: what neither shines nor takes the colour of the plants, as the rock around the
    // crystals of a mineral and the soil under the grass (TilePainter, kDull).
    float own = clamp((texel.a - 0.982) / 0.018, 0.0, 1.0);
    vec3 light = max(inLight * mix(vec3(1.0), inTint, own), inShine * own);
#endif
    vec3 color = texel.rgb * light;
    float alpha = 1.0;
#if defined(STRATES_WATER)
    // The more the look skims the water, the more sky it shows.
    vec3 normal = normalize(cross(dFdx(inView), dFdy(inView)));
    vec3 look = normalize(inView);
    float grazing = 1.0 - abs(dot(normal, look));
    float mirror = 0.08 + 0.75 * pow(grazing, 4.0);
    vec3 up = look; up.y = abs(up.y);
    color = mix(color, SkyColor(up), mirror * clamp(inLight.g * 2.0, 0.0, 1.0));
    if (abs(normal.y) < 0.3)   // what falls: threads of foam that go down, in the grain of the tiles
    {
        vec3 world = inView + frame.eye.xyz;
        float across = floor((abs(normal.x) > 0.5 ? world.z : world.x) * 16.0), own = fract(sin(across * 12.9898) * 43758.5453);
        float along = fract(floor((world.y + frame.eye.w * (4.0 + 3.0 * own)) * 8.0) / 8.0 * (0.10 + 0.08 * own) + own * 7.0);
        float foam = smoothstep(0.45, 0.95, along) * (0.35 + 0.5 * own);
        color = mix(color, vec3(0.88, 0.97, 1.0) * inLight, foam);
        alpha = mix(alpha, 0.97, foam);
    }
    alpha = mix(texel.a, 0.96, mirror);
#endif
    outColor = vec4(mix(color, inFog.rgb, inFog.a), mix(alpha, 1.0, inFog.a));
}
