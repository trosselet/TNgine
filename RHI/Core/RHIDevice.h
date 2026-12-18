#ifndef RHI_DEVICE_H__INCLUDED
#define RHI_DEVICE_H__INCLUDED

#include "RHICapabilities.h"
#include "../RHITypes.h"
#include "../RHIEnums.h"
#include "../RHIFormats.h"
#include "../Resources/RHIBuffer.h"
#include "../Resources/RHITexture.h"
#include "../Resources/RHIShader.h"
#include "../Resources/RHISampler.h"
#include "../Pipeline/RHIPipeline.h"
#include "../Commands/RHICommandList.h"

namespace TNgine
{
    class IWindow;

    struct RHIDeviceDesc
    {
        Backend API = Backend::Auto;

        IWindow* Window = nullptr;

        bool EnableValidation = false;

        bool VSync = true;

        // CPU can record frame N+1 while the GPU renders frame N.
        uint32 FramesInFlight = 2;

        // Optional file used to persist the driver pipeline cache between runs.
        std::string PipelineCachePath;
    };

    // The single entry point of the rendering hardware interface.
    // Owns the swapchain of its window and the per-frame synchronisation.
    //
    //   if (device->BeginFrame()) {
    //       RHICommandList& cmd = device->GetCommandList();
    //       cmd.BeginRendering({});          // clears the back buffer
    //       cmd.BindPipeline(pipeline.get());
    //       cmd.Draw(3);
    //       cmd.EndRendering();
    //       device->EndFrame();              // submit + present
    //   }
    class RHIDevice
    {
    public:

        virtual ~RHIDevice() = default;

        // Creates a device for desc.API (Auto picks the best registered backend).
        static Scope<RHIDevice> Create(const RHIDeviceDesc& desc);

        // ---- Info ----

        virtual Backend GetBackend() const = 0;

        virtual ShaderFormat GetShaderFormat() const = 0;

        virtual const RHIAdapterInfo& GetAdapterInfo() const = 0;

        virtual const RHICapabilities& GetCapabilities() const = 0;

        // ---- Resources ----

        virtual Ref<RHIBuffer> CreateBuffer(const BufferDesc& desc) = 0;

        virtual Ref<RHITexture> CreateTexture(const TextureDesc& desc) = 0;

        virtual Ref<RHISampler> CreateSampler(const SamplerDesc& desc) = 0;

        virtual Ref<RHIShader> CreateShader(const ShaderDesc& desc) = 0;

        virtual Ref<RHIPipeline> CreateGraphicsPipeline(const GraphicsPipelineDesc& desc) = 0;

        // Copies tightly packed pixels into a texture region (staged + synchronous).
        // A Sampled texture is left ready for sampling. Do not call it on a texture
        // that the current frame renders into.
        virtual void UploadTexture(RHITexture* texture, const void* data, const TextureRegion& region = {}) = 0;
        // Its first level's pixels, tightly packed (synchronous: waits for the GPU; tools, bakes).
        // The texture needs TransferSrc. False when it cannot be read.
        virtual bool ReadTexture(RHITexture* texture, std::vector<uint8>& out) = 0;

        // ---- Frame ----

        // Returns false when nothing should be rendered this frame (minimized, swapchain being rebuilt).
        virtual bool BeginFrame() = 0;

        virtual RHICommandList& GetCommandList() = 0;

        virtual void EndFrame() = 0;

        virtual RHITexture* GetBackBuffer() = 0;

        virtual RHIFormat GetSwapchainFormat() const = 0;

        virtual Extent2D GetSwapchainExtent() const = 0;

        // Call when the framebuffer size changed (the backend also self-detects).
        virtual void OnResize(uint32 width, uint32 height) = 0;

        virtual void SetVSync(bool enabled) = 0;

        virtual bool IsVSync() const = 0;

        // Blocks until the GPU is idle (shutdown, heavy reloads).
        virtual void WaitIdle() = 0;

        virtual uint64 GetFrameIndex() const = 0;

        virtual uint32 GetFramesInFlight() const = 0;

        // GPU times of the last finished frame: one entry per debug label scope, in the
        // order they began. Empty without timestamp support.
        virtual const std::vector<GpuTiming>& GetGpuTimings() const = 0;

        virtual float GetGpuFrameTime() const = 0;   // whole frame on the GPU, ms (0 = unknown)
    };

    // ---- Backend registry ----
    // Each backend registers a factory; the engine picks one at runtime, so several
    // APIs can be compiled into the same executable and selected by config/CLI.
    using RHIDeviceFactory = Scope<RHIDevice>(*)(const RHIDeviceDesc&);

    class RHIBackendRegistry
    {
    public:
        static void Register(Backend backend, RHIDeviceFactory factory);

        static bool IsAvailable(Backend backend);

        // Backends compiled in, in preference order for this platform.
        static std::vector<Backend> GetAvailableBackends();

        static RHIDeviceFactory GetFactory(Backend backend);
    };
}

#endif
