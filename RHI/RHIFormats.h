#ifndef RHI_FORMATS_H__INCLUDED
#define RHI_FORMATS_H__INCLUDED

#include <Core/PrimitivesTypes.h>

namespace TNgine
{
    enum class RHIFormat
    {
        Unknown,

        R8_UNORM,
        R8_SNORM,

        RG8_UNORM,
        RG8_SNORM,

        RGBA8_UNORM,
        RGBA8_SRGB,

        BGRA8_UNORM,
        BGRA8_SRGB,

        R16_FLOAT,
        RG16_FLOAT,
        RGBA16_FLOAT,

        R32_FLOAT,
        RG32_FLOAT,
        RGB32_FLOAT,
        RGBA32_FLOAT,

        R32_UINT,
        RG32_UINT,
        RGBA32_UINT,

        D16_UNORM,
        D24_UNORM_S8_UINT,
        D32_FLOAT,

        BC1,
        BC3,
        BC5,
        BC7,
        BC7_SRGB,

        // Pipeline/attachment placeholder resolved to the device's swapchain format.
        Swapchain
    };

    inline bool IsDepthFormat(RHIFormat format)
    {
        return format == RHIFormat::D16_UNORM || format == RHIFormat::D24_UNORM_S8_UINT || format == RHIFormat::D32_FLOAT;
    }

    inline bool HasStencil(RHIFormat format)
    {
        return format == RHIFormat::D24_UNORM_S8_UINT;
    }

    // Block-compressed formats: bytes of a 4 x 4 block (0: not one of them).
    inline uint32 GetFormatBlockSize(RHIFormat format)
    {
        switch (format)
        {
        case RHIFormat::BC1:            return 8;
        case RHIFormat::BC3:
        case RHIFormat::BC5:
        case RHIFormat::BC7:
        case RHIFormat::BC7_SRGB:       return 16;
        default:                        return 0;
        }
    }

    // Size in bytes of one element (vertex attribute / uncompressed texel).
    inline uint32 GetFormatSize(RHIFormat format)
    {
        switch (format)
        {
        case RHIFormat::R8_UNORM:
        case RHIFormat::R8_SNORM:       return 1;
        case RHIFormat::RG8_UNORM:
        case RHIFormat::RG8_SNORM:
        case RHIFormat::R16_FLOAT:
        case RHIFormat::D16_UNORM:      return 2;
        case RHIFormat::RGBA8_UNORM:
        case RHIFormat::RGBA8_SRGB:
        case RHIFormat::BGRA8_UNORM:
        case RHIFormat::BGRA8_SRGB:
        case RHIFormat::RG16_FLOAT:
        case RHIFormat::R32_FLOAT:
        case RHIFormat::R32_UINT:
        case RHIFormat::D24_UNORM_S8_UINT:
        case RHIFormat::D32_FLOAT:      return 4;
        case RHIFormat::RGBA16_FLOAT:
        case RHIFormat::RG32_FLOAT:
        case RHIFormat::RG32_UINT:      return 8;
        case RHIFormat::RGB32_FLOAT:    return 12;
        case RHIFormat::RGBA32_FLOAT:
        case RHIFormat::RGBA32_UINT:    return 16;
        default:                        return 0;
        }
    }
}

#endif
