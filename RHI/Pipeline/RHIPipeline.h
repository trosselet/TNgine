#ifndef RHI_PIPELINE_H__INCLUDED
#define RHI_PIPELINE_H__INCLUDED

#include <vector>

#include "../RHIResource.h"
#include "../RHITypes.h"
#include "../RHIEnums.h"
#include "../RHIFormats.h"

namespace TNgine
{
    class RHIShader;

    struct VertexAttribute
    {
        uint32 Location = 0;
        uint32 Binding = 0;
        RHIFormat Format = RHIFormat::RGB32_FLOAT;
        uint32 Offset = 0;
    };

    struct VertexBufferLayout
    {
        uint32 Binding = 0;
        uint32 Stride = 0;
        VertexInputRate InputRate = VertexInputRate::PerVertex;
    };

    struct VertexLayout
    {
        std::vector<VertexBufferLayout> Buffers;
        std::vector<VertexAttribute> Attributes;

        // Convenience builder for the common single interleaved buffer case:
        //   VertexLayout::Interleaved({ RHIFormat::RGB32_FLOAT, RHIFormat::RGB32_FLOAT })
        static VertexLayout Interleaved(std::initializer_list<RHIFormat> formats, uint32 binding = 0)
        {
            VertexLayout layout;
            uint32 offset = 0;
            uint32 location = 0;
            for (RHIFormat format : formats)
            {
                layout.Attributes.push_back({ location++, binding, format, offset });
                offset += GetFormatSize(format);
            }
            layout.Buffers.push_back({ binding, offset, VertexInputRate::PerVertex });
            return layout;
        }
    };

    struct RasterizerState
    {
        PolygonMode Polygon = PolygonMode::Fill;
        CullMode Cull = CullMode::Back;
        FrontFace Front = FrontFace::CounterClockWise;
        float32 LineWidth = 1.0f;

        // Depth bias (shadow maps): depth += Constant * r + Slope * max depth slope.
        float32 DepthBiasConstant = 0.0f;
        float32 DepthBiasSlope = 0.0f;
    };

    struct DepthState
    {
        bool TestEnable = false;
        bool WriteEnable = false;
        CompareOp Compare = CompareOp::Less;
    };

    struct GraphicsPipelineDesc
    {
        Ref<RHIShader> VertexShader;
        Ref<RHIShader> FragmentShader;

        VertexLayout Vertex;

        PrimitiveTopology Topology = PrimitiveTopology::TriangleList;

        RasterizerState Rasterizer;

        DepthState Depth;

        BlendMode Blend = BlendMode::Opaque;

        // Render target formats this pipeline draws into (dynamic rendering, no render pass objects).
        std::vector<RHIFormat> ColorFormats = { RHIFormat::Swapchain };
        RHIFormat DepthFormat = RHIFormat::Unknown;

        // Bytes of push constants this pipeline uses (<= kPushConstantSize = 128).
        // Every pipeline shares one layout (bindless tables + 128 bytes of push constants),
        // so switching pipelines never invalidates bound resources.
        uint32 PushConstantSize = 0;

        std::string DebugName;
    };

    class RHIPipeline : public RHIResource
    {
    public:

        virtual ~RHIPipeline() = default;
    };
}

#endif
