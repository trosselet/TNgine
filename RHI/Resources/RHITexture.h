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

        std::string DebugName;
    };

    class RHITexture : public RHIResource
    {
    public:

        virtual ~RHITexture() = default;

        virtual const TextureDesc& GetDesc() const = 0;

        uint32 GetWidth() const { return GetDesc().Width; }

        uint32 GetHeight() const { return GetDesc().Height; }

        RHIFormat GetFormat() const { return GetDesc().Format; }
    };
}

#endif
