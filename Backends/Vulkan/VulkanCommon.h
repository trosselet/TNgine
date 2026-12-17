#ifndef VULKAN_COMMON_H__INCLUDED
#define VULKAN_COMMON_H__INCLUDED

// Private header of the Vulkan backend: never include it from engine/game code.

#ifndef VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
#define VULKAN_HPP_NO_STRUCT_CONSTRUCTORS
#endif
#include <vulkan/vulkan_raii.hpp>

#include <vma/vk_mem_alloc.h>

#include <Core/include.h>
#include <RHI/RHI.h>

// winnt.h macros that collide with vulkan.hpp type names (after every include).
#ifdef MemoryBarrier
#undef MemoryBarrier
#endif

namespace TNgine::Vulkan
{
	using DeviceDispatcher = std::remove_cv_t<std::remove_pointer_t<decltype(std::declval<vk::raii::Device&>().getDispatcher())>>;

	inline vk::Format ToVkFormat(RHIFormat format)
	{
		switch (format)
		{
		case RHIFormat::R8_UNORM:          return vk::Format::eR8Unorm;
		case RHIFormat::R8_SNORM:          return vk::Format::eR8Snorm;
		case RHIFormat::RG8_UNORM:         return vk::Format::eR8G8Unorm;
		case RHIFormat::RG8_SNORM:         return vk::Format::eR8G8Snorm;
		case RHIFormat::RGBA8_UNORM:       return vk::Format::eR8G8B8A8Unorm;
		case RHIFormat::RGBA8_SRGB:        return vk::Format::eR8G8B8A8Srgb;
		case RHIFormat::BGRA8_UNORM:       return vk::Format::eB8G8R8A8Unorm;
		case RHIFormat::BGRA8_SRGB:        return vk::Format::eB8G8R8A8Srgb;
		case RHIFormat::R16_FLOAT:         return vk::Format::eR16Sfloat;
		case RHIFormat::RG16_FLOAT:        return vk::Format::eR16G16Sfloat;
		case RHIFormat::RGBA16_FLOAT:      return vk::Format::eR16G16B16A16Sfloat;
		case RHIFormat::R32_FLOAT:         return vk::Format::eR32Sfloat;
		case RHIFormat::RG32_FLOAT:        return vk::Format::eR32G32Sfloat;
		case RHIFormat::RGB32_FLOAT:       return vk::Format::eR32G32B32Sfloat;
		case RHIFormat::RGBA32_FLOAT:      return vk::Format::eR32G32B32A32Sfloat;
		case RHIFormat::R32_UINT:          return vk::Format::eR32Uint;
		case RHIFormat::RG32_UINT:         return vk::Format::eR32G32Uint;
		case RHIFormat::RGBA32_UINT:       return vk::Format::eR32G32B32A32Uint;
		case RHIFormat::D16_UNORM:         return vk::Format::eD16Unorm;
		case RHIFormat::D24_UNORM_S8_UINT: return vk::Format::eD24UnormS8Uint;
		case RHIFormat::D32_FLOAT:         return vk::Format::eD32Sfloat;
		case RHIFormat::BC1:               return vk::Format::eBc1RgbaUnormBlock;
		case RHIFormat::BC3:               return vk::Format::eBc3UnormBlock;
		case RHIFormat::BC5:               return vk::Format::eBc5UnormBlock;
		case RHIFormat::BC7:               return vk::Format::eBc7UnormBlock;
		case RHIFormat::BC7_SRGB:          return vk::Format::eBc7SrgbBlock;
		default:                           return vk::Format::eUndefined;
		}
	}

	inline RHIFormat FromVkFormat(vk::Format format)
	{
		switch (format)
		{
		case vk::Format::eR8G8B8A8Unorm: return RHIFormat::RGBA8_UNORM;
		case vk::Format::eR8G8B8A8Srgb:  return RHIFormat::RGBA8_SRGB;
		case vk::Format::eB8G8R8A8Unorm: return RHIFormat::BGRA8_UNORM;
		case vk::Format::eB8G8R8A8Srgb:  return RHIFormat::BGRA8_SRGB;
		case vk::Format::eR16G16B16A16Sfloat: return RHIFormat::RGBA16_FLOAT;
		default:                         return RHIFormat::Unknown;
		}
	}

	inline vk::CompareOp ToVk(CompareOp op)
	{
		switch (op)
		{
		case CompareOp::Never:        return vk::CompareOp::eNever;
		case CompareOp::Less:         return vk::CompareOp::eLess;
		case CompareOp::Equal:        return vk::CompareOp::eEqual;
		case CompareOp::LessEqual:    return vk::CompareOp::eLessOrEqual;
		case CompareOp::Greater:      return vk::CompareOp::eGreater;
		case CompareOp::NotEqual:     return vk::CompareOp::eNotEqual;
		case CompareOp::GreaterEqual: return vk::CompareOp::eGreaterOrEqual;
		case CompareOp::Always:       return vk::CompareOp::eAlways;
		}
		return vk::CompareOp::eLess;
	}

	inline vk::PrimitiveTopology ToVk(PrimitiveTopology topology)
	{
		switch (topology)
		{
		case PrimitiveTopology::TriangleList:  return vk::PrimitiveTopology::eTriangleList;
		case PrimitiveTopology::TriangleStrip: return vk::PrimitiveTopology::eTriangleStrip;
		case PrimitiveTopology::LineList:      return vk::PrimitiveTopology::eLineList;
		case PrimitiveTopology::LineStrip:     return vk::PrimitiveTopology::eLineStrip;
		case PrimitiveTopology::PointList:     return vk::PrimitiveTopology::ePointList;
		}
		return vk::PrimitiveTopology::eTriangleList;
	}

	inline vk::PolygonMode ToVk(PolygonMode mode)
	{
		switch (mode)
		{
		case PolygonMode::Fill:  return vk::PolygonMode::eFill;
		case PolygonMode::Line:  return vk::PolygonMode::eLine;
		case PolygonMode::Point: return vk::PolygonMode::ePoint;
		}
		return vk::PolygonMode::eFill;
	}

	inline vk::CullModeFlags ToVk(CullMode mode)
	{
		switch (mode)
		{
		case CullMode::None:  return vk::CullModeFlagBits::eNone;
		case CullMode::Front: return vk::CullModeFlagBits::eFront;
		case CullMode::Back:  return vk::CullModeFlagBits::eBack;
		}
		return vk::CullModeFlagBits::eNone;
	}

	inline vk::ShaderStageFlags ToVk(ShaderStage stage)
	{
		vk::ShaderStageFlags flags;
		if (HasFlag(stage, ShaderStage::Vertex))         flags |= vk::ShaderStageFlagBits::eVertex;
		if (HasFlag(stage, ShaderStage::Fragment))       flags |= vk::ShaderStageFlagBits::eFragment;
		if (HasFlag(stage, ShaderStage::Compute))        flags |= vk::ShaderStageFlagBits::eCompute;
		if (HasFlag(stage, ShaderStage::Geometry))       flags |= vk::ShaderStageFlagBits::eGeometry;
		if (HasFlag(stage, ShaderStage::TessControl))    flags |= vk::ShaderStageFlagBits::eTessellationControl;
		if (HasFlag(stage, ShaderStage::TessEvaluation)) flags |= vk::ShaderStageFlagBits::eTessellationEvaluation;
		return flags;
	}

	inline vk::AttachmentLoadOp ToVk(LoadOp op)
	{
		switch (op)
		{
		case LoadOp::Load:     return vk::AttachmentLoadOp::eLoad;
		case LoadOp::Clear:    return vk::AttachmentLoadOp::eClear;
		case LoadOp::DontCare: return vk::AttachmentLoadOp::eDontCare;
		}
		return vk::AttachmentLoadOp::eClear;
	}

	inline vk::AttachmentStoreOp ToVk(StoreOp op)
	{
		return op == StoreOp::Store ? vk::AttachmentStoreOp::eStore : vk::AttachmentStoreOp::eDontCare;
	}

	inline vk::ImageAspectFlags GetAspect(RHIFormat format)
	{
		if (IsDepthFormat(format))
		{
			return HasStencil(format) ? (vk::ImageAspectFlagBits::eDepth | vk::ImageAspectFlagBits::eStencil) : vk::ImageAspectFlags(vk::ImageAspectFlagBits::eDepth);
		}
		return vk::ImageAspectFlagBits::eColor;
	}
}

#endif // !VULKAN_COMMON_H__INCLUDED
