#ifndef RHI_SHADER_H__INCLUDED
#define RHI_SHADER_H__INCLUDED

#include <vector>

#include "../RHIResource.h"
#include "../RHIEnums.h"

namespace TNgine
{
    struct ShaderDesc
    {
        ShaderStage Stage = ShaderStage::Vertex;

        // Backend bytecode (see RHIDevice::GetShaderFormat()).
        std::vector<byte> ByteCode;

        std::string EntryPoint = "main";

        std::string DebugName;
    };

    class RHIShader : public RHIResource
    {
    public:

        virtual ~RHIShader() = default;

        virtual ShaderStage GetStage() const = 0;

        virtual const std::string& GetEntryPoint() const = 0;
    };
}

#endif
