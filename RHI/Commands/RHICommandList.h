#ifndef RHI_COMMAND_LIST_H__INCLUDED
#define RHI_COMMAND_LIST_H__INCLUDED

#include <vector>

#include "../RHITypes.h"
#include "../RHIEnums.h"

namespace TNgine
{
    class RHIBuffer;
    class RHITexture;
    class RHIPipeline;

    struct ColorAttachment
    {
        RHITexture* Texture = nullptr;   // nullptr = current back buffer
        LoadOp Load = LoadOp::Clear;
        StoreOp Store = StoreOp::Store;
        ClearColor Clear = {};
    };

    struct DepthAttachment
    {
        RHITexture* Texture = nullptr;
        LoadOp Load = LoadOp::Clear;
        StoreOp Store = StoreOp::DontCare;
        ClearDepthStencil Clear = {};
    };

    // Dynamic rendering: no render pass / framebuffer objects to manage.
    // Resource transitions (layouts / barriers) are handled by the backend: a target
    // created with TextureUsage::Sampled is ready to be sampled after EndRendering().
    struct RenderingInfo
    {
        std::vector<ColorAttachment> Colors = { ColorAttachment{} };
        DepthAttachment Depth;          // Depth.Texture == nullptr -> no depth
        Extent2D RenderArea = {};       // {0,0} = size of the first attachment
    };

    class RHICommandList
    {
    public:

        virtual ~RHICommandList() = default;

        virtual void BeginRendering(const RenderingInfo& info) = 0;

        virtual void EndRendering() = 0;

        virtual void BindPipeline(RHIPipeline* pipeline) = 0;

        virtual void BindVertexBuffer(RHIBuffer* buffer, uint32 binding = 0, DeviceSize offset = 0) = 0;

        virtual void BindIndexBuffer(RHIBuffer* buffer, IndexType type = IndexType::UInt32, DeviceSize offset = 0) = 0;

        virtual void PushConstants(const void* data, uint32 size, uint32 offset = 0) = 0;

        template<typename T>
        void PushConstants(const T& data) { PushConstants(&data, static_cast<uint32>(sizeof(T)), 0); }

        // Y-up viewport on every backend (Vulkan's is flipped internally).
        virtual void SetViewport(const Viewport& viewport) = 0;

        // Pixels, origin at the top-left of the render target on every backend.
        virtual void SetScissor(const ScissorRect& scissor) = 0;

        virtual void Draw(uint32 vertexCount, uint32 instanceCount = 1, uint32 firstVertex = 0, uint32 firstInstance = 0) = 0;

        virtual void DrawIndexed(uint32 indexCount, uint32 instanceCount = 1, uint32 firstIndex = 0, int32 vertexOffset = 0, uint32 firstInstance = 0) = 0;

        virtual void CopyBuffer(RHIBuffer* src, RHIBuffer* dst, DeviceSize size, DeviceSize srcOffset = 0, DeviceSize dstOffset = 0) = 0;

        // Debug markers (RenderDoc / Nsight / PIX).
        virtual void BeginDebugLabel(const char* name, const ClearColor& color = { 1, 1, 1, 1 }) = 0;

        virtual void EndDebugLabel() = 0;

        // Backend native object (VkCommandBuffer, ID3D12GraphicsCommandList*, ...),
        // for code that must talk to the graphics API directly.
        virtual void* GetNativeHandle() const = 0;
    };

    // RAII debug label: `TNGINE_GPU_SCOPE(cmd, "Shadows");`
    class ScopedDebugLabel
    {
    public:
        ScopedDebugLabel(RHICommandList& cmd, const char* name) : m_Cmd(cmd) { m_Cmd.BeginDebugLabel(name); }
        ~ScopedDebugLabel() { m_Cmd.EndDebugLabel(); }
    private:
        RHICommandList& m_Cmd;
    };
}

#define TNGINE_GPU_SCOPE_CONCAT_INNER(a, b) a##b
#define TNGINE_GPU_SCOPE_CONCAT(a, b) TNGINE_GPU_SCOPE_CONCAT_INNER(a, b)
#define TNGINE_GPU_SCOPE(cmd, name) ::TNgine::ScopedDebugLabel TNGINE_GPU_SCOPE_CONCAT(_gpuScope, __LINE__)(cmd, name)

#endif
