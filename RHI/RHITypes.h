#ifndef RHI_TYPES_H__INCLUDED
#define RHI_TYPES_H__INCLUDED

#include <memory>
#include <string>
#include <Core/PrimitivesTypes.h>

namespace TNgine
{
    // RHI objects are reference counted: a pipeline keeps its shaders alive,
    // hot reload can swap a resource while the old one is still in flight, and
    // backends defer the real GPU destruction until the GPU is done with it.
    template<typename T>
    using Ref = std::shared_ptr<T>;

    template<typename T>
    using Scope = std::unique_ptr<T>;

    template<typename T, typename... Args>
    Ref<T> MakeRef(Args&&... args) { return std::make_shared<T>(std::forward<Args>(args)...); }

    template<typename T, typename... Args>
    Scope<T> MakeScope(Args&&... args) { return std::make_unique<T>(std::forward<Args>(args)...); }

    /*-----GPU-----*/

    using GPUAddress = uint64;
    using DeviceSize = uint64;

    /*-----STRUCTS-----*/

    struct Viewport
    {
        float32 X = 0.0f;
        float32 Y = 0.0f;

        float32 Width = 0.0f;
        float32 Height = 0.0f;

        float32 MinDepth = 0.0f;
        float32 MaxDepth = 1.0f;
    };

    struct ScissorRect
    {
        int32 X = 0;
        int32 Y = 0;

        uint32 Width = 0;
        uint32 Height = 0;
    };

    struct ClearColor
    {
        float32 R = 0.0f;
        float32 G = 0.0f;
        float32 B = 0.0f;
        float32 A = 1.0f;
    };

    struct ClearDepthStencil
    {
        float32 Depth = 1.0f;
        uint32 Stencil = 0;
    };

    struct Extent2D
    {
        uint32 Width = 0;
        uint32 Height = 0;
    };

    struct Extent3D
    {
        uint32 Width = 0;
        uint32 Height = 0;
        uint32 Depth = 1;
    };

    // GPU time of one debug label scope (TNGINE_GPU_SCOPE) in a finished frame.
    struct GpuTiming
    {
        std::string Name;
        uint32 Depth = 0;           // nesting level, 0 = outermost
        float Milliseconds = 0.0f;
    };
}

#endif
