#ifndef RHI_ENUMS_H__INCLUDED
#define RHI_ENUMS_H__INCLUDED

#include <type_traits>
#include <Core/PrimitivesTypes.h>

// Enables |, &, ~ and HasFlag() on a scoped enum used as a bit mask.
#define TNGINE_ENUM_FLAGS(EnumType) \
    inline constexpr EnumType operator|(EnumType a, EnumType b) { using U = std::underlying_type_t<EnumType>; return static_cast<EnumType>(static_cast<U>(a) | static_cast<U>(b)); } \
    inline constexpr EnumType operator&(EnumType a, EnumType b) { using U = std::underlying_type_t<EnumType>; return static_cast<EnumType>(static_cast<U>(a) & static_cast<U>(b)); } \
    inline constexpr EnumType operator~(EnumType a) { using U = std::underlying_type_t<EnumType>; return static_cast<EnumType>(~static_cast<U>(a)); } \
    inline constexpr EnumType& operator|=(EnumType& a, EnumType b) { a = a | b; return a; } \
    inline constexpr bool HasFlag(EnumType value, EnumType flag) { using U = std::underlying_type_t<EnumType>; return (static_cast<U>(value) & static_cast<U>(flag)) != 0; }

namespace TNgine
{
    enum class Backend
    {
        Auto,       // Best backend for the current platform
        Vulkan,
        OpenGL,
        DirectX12,
        Metal
    };

    inline const char* ToString(Backend backend)
    {
        switch (backend)
        {
        case Backend::Auto:      return "Auto";
        case Backend::Vulkan:    return "Vulkan";
        case Backend::OpenGL:    return "OpenGL";
        case Backend::DirectX12: return "DirectX12";
        case Backend::Metal:     return "Metal";
        }
        return "Unknown";
    }

    // Bytecode a backend consumes. The shader system compiles sources to this.
    enum class ShaderFormat
    {
        SPIRV,  // Vulkan (and OpenGL 4.6 via GL_ARB_gl_spirv)
        DXIL,   // DirectX 12
        GLSL,   // OpenGL source
        MSL     // Metal
    };

    enum class ShaderStage : uint32
    {
        None = 0,

        Vertex = 1 << 0,
        Fragment = 1 << 1,
        Compute = 1 << 2,
        Geometry = 1 << 3,
        TessControl = 1 << 4,
        TessEvaluation = 1 << 5,

        AllGraphics = Vertex | Fragment | Geometry | TessControl | TessEvaluation,
        All = AllGraphics | Compute
    };
    TNGINE_ENUM_FLAGS(ShaderStage)

    enum class BufferUsage : uint32
    {
        None = 0,

        Vertex = 1 << 0,
        Index = 1 << 1,
        Uniform = 1 << 2,
        Storage = 1 << 3,
        Indirect = 1 << 4,

        TransferSrc = 1 << 5,
        TransferDst = 1 << 6
    };
    TNGINE_ENUM_FLAGS(BufferUsage)

    enum class TextureUsage : uint32
    {
        None = 0,

        Sampled = 1 << 0,
        Storage = 1 << 1,
        RenderTarget = 1 << 2,
        DepthStencil = 1 << 3,

        TransferSrc = 1 << 4,
        TransferDst = 1 << 5
    };
    TNGINE_ENUM_FLAGS(TextureUsage)

    enum class MemoryUsage
    {
        GPUOnly,    // Fastest for the GPU; filled through a staging upload
        CPUToGPU,   // Persistently mapped, written by the CPU every frame (uniforms, dynamic VB)
        GPUToCPU    // Read-back
    };

    enum class TextureType
    {
        Texture2D,
        Texture3D,
        TextureCube
    };

    enum class IndexType
    {
        UInt16,
        UInt32
    };

    enum class PrimitiveTopology
    {
        TriangleList,
        TriangleStrip,

        LineList,
        LineStrip,

        PointList
    };

    enum class PolygonMode
    {
        Fill,
        Line,
        Point
    };

    enum class CullMode
    {
        None,
        Front,
        Back
    };

    // Winding as seen with a Y-up NDC (the engine flips Vulkan's viewport so all
    // backends share the OpenGL/D3D convention).
    enum class FrontFace
    {
        ClockWise,
        CounterClockWise
    };

    enum class CompareOp
    {
        Never,
        Less,
        Equal,
        LessEqual,
        Greater,
        NotEqual,
        GreaterEqual,
        Always
    };

    enum class BlendMode
    {
        Opaque,         // No blending
        AlphaBlend,     // src*a + dst*(1-a)
        Additive,       // src + dst
        Premultiplied   // src + dst*(1-a)
    };

    enum class VertexInputRate
    {
        PerVertex,
        PerInstance
    };

    enum class Filter
    {
        Nearest,
        Linear
    };

    enum class MipmapMode
    {
        Nearest,
        Linear
    };

    enum class AddressMode
    {
        Repeat,
        MirroredRepeat,
        ClampToEdge,
        ClampToBorder
    };

    // Returned by GetBindlessIndex() for resources that are not shader visible.
    inline constexpr uint32 InvalidBindlessIndex = ~0u;

    enum class LoadOp
    {
        Load,
        Clear,
        DontCare
    };

    enum class StoreOp
    {
        Store,
        DontCare
    };

    enum class QueueType
    {
        Graphics,
        Compute,
        Transfer
    };

    enum class ResourceState
    {
        Undefined,

        RenderTarget,

        DepthWrite,
        DepthRead,

        ShaderRead,
        ShaderWrite,

        CopySrc,
        CopyDst,

        Present
    };
}

#endif
