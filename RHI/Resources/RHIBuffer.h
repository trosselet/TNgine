#ifndef RHI_BUFFER_H__INCLUDED
#define RHI_BUFFER_H__INCLUDED

#include "../RHIResource.h"
#include "../RHITypes.h"
#include "../RHIEnums.h"

namespace TNgine
{
    struct BufferDesc
    {
        DeviceSize Size = 0;

        BufferUsage Usage = BufferUsage::None;

        MemoryUsage Memory = MemoryUsage::GPUOnly;

        // Optional: copied into the buffer at creation (staging upload for GPUOnly).
        const void* InitialData = nullptr;

        std::string DebugName;
    };

    class RHIBuffer : public RHIResource
    {
    public:

        virtual ~RHIBuffer() = default;

        virtual DeviceSize GetSize() const = 0;

        virtual BufferUsage GetUsage() const = 0;

        virtual MemoryUsage GetMemoryUsage() const = 0;

        // CPU-visible buffers only (CPUToGPU / GPUToCPU): persistently mapped pointer.
        virtual void* GetMappedData() = 0;

        // Writes into a CPU-visible buffer. For GPUOnly buffers, re-create or use a copy.
        virtual void Upload(const void* data, DeviceSize size, DeviceSize offset = 0) = 0;

        // Bindless: buffers created with BufferUsage::Storage get a slot in a global table.
        // Shaders read them by index (TNG_BUFFER_ARRAY in Shaders/Engine/bindless.glsl).
        // InvalidBindlessIndex for other buffers.
        virtual uint32 GetBindlessIndex() const = 0;
    };
}

#endif
