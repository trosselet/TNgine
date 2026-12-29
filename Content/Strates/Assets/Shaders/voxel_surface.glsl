#include "frame.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) in vec3 inLight;
layout(location = 2) in vec4 inFog;
layout(location = 3) in vec3 inView;
layout(location = 4) in vec3 inShine;
layout(location = 0) out vec4 outColor;

void main()
{
    vec4 texel = texture(sampler2D(textures[pc.atlas], samplers[pc.tileSampler]), inUV);
#if defined(STRATES_CUTOUT)
    if (texel.a < 0.45) discard;
#endif
#if defined(STRATES_CUTOUT) || defined(STRATES_WATER)
    vec3 light = max(inLight, inShine);
#else
    // A little less than opaque: the rock around the crystals of a mineral, that does not shine (TilePainter, kDull).
    vec3 light = max(inLight, inShine * clamp((texel.a - 0.982) / 0.018, 0.0, 1.0));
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
    alpha = mix(texel.a, 0.96, mirror);
#endif
    outColor = vec4(mix(color, inFog.rgb, inFog.a), mix(alpha, 1.0, inFog.a));
}
