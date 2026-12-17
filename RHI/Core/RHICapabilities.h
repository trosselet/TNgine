#ifndef RHI_CAPABILITIES_H__INCLUDED
#define RHI_CAPABILITIES_H__INCLUDED

#include <string>
#include <Core/PrimitivesTypes.h>

namespace TNgine
{
    enum class AdapterType
    {
        Unknown,
        Integrated,
        Discrete,
        Virtual,
        CPU
    };

    struct RHIAdapterInfo
    {
        std::string Name;
        std::string DriverVersion;
        std::string APIVersion;
        AdapterType Type = AdapterType::Unknown;
        uint32 VendorID = 0;
        uint32 DeviceID = 0;
        uint64 DedicatedVideoMemory = 0;
    };

    struct RHICapabilities
    {
        bool RayTracing = false;

        bool MeshShaders = false;

        bool Bindless = false;

        bool MultiDrawIndirect = false;

        bool WireframeFill = false;

        bool SamplerAnisotropy = false;

        // Textures in the BC formats (four times smaller).
        bool BlockCompression = false;

        // GPU timestamps: debug label scopes are timed (RHIDevice::GetGpuTimings).
        bool Timestamps = false;

        uint32 MaxTextureSize = 4096;

        float MaxSamplerAnisotropy = 1.0f;

        // Push constants available to every pipeline (all pipelines share one layout).
        uint32 MaxPushConstantSize = 128;

        // Size of the global bindless tables.
        uint32 MaxBindlessTextures = 0;
        uint32 MaxBindlessSamplers = 0;
        uint32 MaxBindlessBuffers = 0;
    };

    // Push constant budget guaranteed on every backend.
    inline constexpr uint32 kPushConstantSize = 128;
}

#endif // !RHI_CAPABILITIES_H__INCLUDED
