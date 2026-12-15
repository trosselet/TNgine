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

// Storage buffers: declare a typed view of the buffer table, then index it:
//   struct ObjectData { mat4 model; };
//   TNG_BUFFER_ARRAY(ObjectData, tngObjects);
//   ObjectData o = tngObjects[bufferIndex].items[i];
// (several declarations may alias binding 2, one per element type).
#define TNG_BUFFER_ARRAY(Type, Name) \
    layout(set = 0, binding = 2, std430) readonly buffer Name##_Block { Type items[]; } Name[]

vec4 SampleTexture(uint textureIndex, uint samplerIndex, vec2 uv)
{
    return texture(sampler2D(tngTextures[nonuniformEXT(textureIndex)], tngSamplers[nonuniformEXT(samplerIndex)]), uv);
}

// An explicit mip level.
vec4 SampleTextureLod(uint textureIndex, uint samplerIndex, vec2 uv, float lod)
{
    return textureLod(sampler2D(tngTextures[nonuniformEXT(textureIndex)], tngSamplers[nonuniformEXT(samplerIndex)]), uv, lod);
}

// Depth comparison through a compare sampler (SamplerDesc::CompareEnable): uvz.z is the reference.
float SampleShadow(uint textureIndex, uint samplerIndex, vec3 uvz)
{
    return texture(sampler2DShadow(tngTextures[nonuniformEXT(textureIndex)], tngSamplers[nonuniformEXT(samplerIndex)]), uvz);
}

vec3 SrgbToLinear(vec3 c)
{
    bvec3 cutoff = lessThanEqual(c, vec3(0.04045));
    vec3 low = c / 12.92;
    vec3 high = pow((c + 0.055) / 1.055, vec3(2.4));
    return mix(high, low, cutoff);
}

#endif
