#ifndef RHI_SAMPLER_H__INCLUDED
#define RHI_SAMPLER_H__INCLUDED

#include "../RHIResource.h"
#include "../RHIEnums.h"

namespace TNgine
{
    struct SamplerDesc
    {
        Filter MinFilter = Filter::Linear;
        Filter MagFilter = Filter::Linear;

        MipmapMode MipFilter = MipmapMode::Linear;

        AddressMode AddressU = AddressMode::Repeat;
        AddressMode AddressV = AddressMode::Repeat;
        AddressMode AddressW = AddressMode::Repeat;

        // > 1 enables anisotropic filtering (clamped to the device limit).
        float32 MaxAnisotropy = 1.0f;

        // Depth comparison (shadow maps): sampling returns the filtered result of
        // "reference <Compare> stored depth" instead of the depth (sampler2DShadow in GLSL).
        bool CompareEnable = false;
        CompareOp Compare = CompareOp::LessEqual;

        std::string DebugName;
    };

    class RHISampler : public RHIResource
    {
    public:

        virtual ~RHISampler() = default;

        // Index of this sampler in the global bindless sampler table (see RHITexture::GetBindlessIndex).
        virtual uint32 GetBindlessIndex() const = 0;
    };
}

#endif
