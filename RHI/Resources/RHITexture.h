#ifndef RHI_TEXTURE_H__INCLUDED
#define RHI_TEXTURE_H__INCLUDED

#include "../RHIResource.h"
#include "../RHITypes.h"
#include "../RHIEnums.h"
#include "../RHIFormats.h"

namespace TNgine
{
    struct TextureDesc
    {
        TextureType Type = TextureType::Texture2D;

        uint32 Width = 1;
        uint32 Height = 1;
        uint32 Depth = 1;

        uint32 MipLevels = 1;
        uint32 ArrayLayers = 1;

        RHIFormat Format = RHIFormat::RGBA8_UNORM;

        TextureUsage Usage = TextureUsage::Sampled;

        // Optional: tightly packed pixels of mip 0 / layer 0, uploaded at creation.
        const void* InitialData = nullptr;

        std::string DebugName;
    };

    // Sub-rectangle of a texture for uploads. Width/Height 0 = whole mip level.
    struct TextureRegion
    {
        uint32 X = 0;
        uint32 Y = 0;
        uint32 Width = 0;
        uint32 Height = 0;
        uint32 MipLevel = 0;
        uint32 ArrayLayer = 0;
    };

    class RHITexture : public RHIResource
    {
    public:

        virtual ~RHITexture() = default;

        virtual const TextureDesc& GetDesc() const = 0;

        uint32 GetWidth() const { return GetDesc().Width; }

        uint32 GetHeight() const { return GetDesc().Height; }

        RHIFormat GetFormat() const { return GetDesc().Format; }

        // Bindless: every texture created with TextureUsage::Sampled gets a slot in a
        // global table bound once per frame. Shaders sample it by index (passed via
        // push constants / buffers), so there are no per-draw descriptor sets:
        //   SampleTexture(textureIndex, samplerIndex, uv)   // Shaders/Engine/bindless.glsl
        // Index 0 is a 1x1 white texture. InvalidBindlessIndex when not sampled.
        virtual uint32 GetBindlessIndex() const = 0;
    };
}

#endif
