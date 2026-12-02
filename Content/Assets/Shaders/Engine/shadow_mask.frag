#version 450

// Cut-out shadows: no shadow where the surface is cut away (alpha below the material's cutoff).

#include "mesh.glsl"

layout(location = 0) in vec2 inUV;
layout(location = 1) flat in uint inObject;

void main()
{
    ObjectData object = tngObjects[pc.objectBuffer].items[inObject];
    float alpha = object.color.a * SampleTexture(object.textures0.x, object.textures0.y, inUV).a;
    if (alpha < uintBitsToFloat(object.textures1.w))
        discard;
}
