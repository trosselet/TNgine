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

        uint32 MaxTextureSize = 4096;

        float MaxSamplerAnisotropy = 1.0f;

        uint32 MaxPushConstantSize = 128;
    };
}

#endif // !RHI_CAPABILITIES_H__INCLUDED
