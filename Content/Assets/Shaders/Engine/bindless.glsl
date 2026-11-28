// Global bindless resource tables (bound once per frame by the engine).
//
//   vec4 c = SampleTexture(textureIndex, samplerIndex, uv);
//
// textureIndex = RHITexture::GetBindlessIndex(), samplerIndex = RHISampler::GetBindlessIndex(),
// usually passed through push constants or a buffer. Index 0 is a 1x1 white texture.

#ifndef TNGINE_BINDLESS_GLSL
#define TNGINE_BINDLESS_GLSL

#extension GL_EXT_nonuniform_qualifier : require

layout(set = 0, binding = 0) uniform texture2D tngTextures[];
layout(set = 0, binding = 1) uniform sampler tngSamplers[];

vec4 SampleTexture(uint textureIndex, uint samplerIndex, vec2 uv)
{
    return texture(sampler2D(tngTextures[nonuniformEXT(textureIndex)], tngSamplers[nonuniformEXT(samplerIndex)]), uv);
}

vec3 SrgbToLinear(vec3 c)
{
    bvec3 cutoff = lessThanEqual(c, vec3(0.04045));
    vec3 low = c / 12.92;
    vec3 high = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(high, low, cutoff);
}

#endif
