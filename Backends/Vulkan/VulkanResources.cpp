#include "VulkanResources.h"
#include "VulkanDevice.h"

#include <cstring>

using namespace TNgine;
using namespace TNgine::Vulkan;

// ------------------------------------------------------------------------------------------------
// Buffer
// ------------------------------------------------------------------------------------------------

VulkanBuffer::VulkanBuffer(VulkanDevice& device, const BufferDesc& desc)
	: m_Device(device), m_Size(desc.Size), m_Usage(desc.Usage), m_Memory(desc.Memory)
{
	m_DebugName = desc.DebugName;

	if (desc.Size == 0)
	{
		CLOG_ERROR("[Vulkan] buffer '{}' has size 0", desc.DebugName);
		return;
	}

	VkBufferUsageFlags usage = 0;
	if (HasFlag(desc.Usage, BufferUsage::Vertex))      usage |= VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
	if (HasFlag(desc.Usage, BufferUsage::Index))       usage |= VK_BUFFER_USAGE_INDEX_BUFFER_BIT;
	if (HasFlag(desc.Usage, BufferUsage::Uniform))     usage |= VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
	if (HasFlag(desc.Usage, BufferUsage::Storage))     usage |= VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
	if (HasFlag(desc.Usage, BufferUsage::Indirect))    usage |= VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT;
	if (HasFlag(desc.Usage, BufferUsage::TransferSrc)) usage |= VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
	if (HasFlag(desc.Usage, BufferUsage::TransferDst)) usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;

	const bool needsStaging = desc.Memory == MemoryUsage::GPUOnly && desc.InitialData != nullptr;
	if (needsStaging)
	{
		usage |= VK_BUFFER_USAGE_TRANSFER_DST_BIT;
	}

	VkBufferCreateInfo bufferInfo{};
	bufferInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
	bufferInfo.size = desc.Size;
	bufferInfo.usage = usage;
	bufferInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

	VmaAllocationCreateInfo allocInfo{};
	allocInfo.usage = VMA_MEMORY_USAGE_AUTO;

	switch (desc.Memory)
	{
	case MemoryUsage::GPUOnly:
		allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
		break;
	case MemoryUsage::CPUToGPU:
		// Persistently mapped; lands in BAR/ReBAR memory when available.
		allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_SEQUENTIAL_WRITE_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
		break;
	case MemoryUsage::GPUToCPU:
		allocInfo.flags = VMA_ALLOCATION_CREATE_HOST_ACCESS_RANDOM_BIT | VMA_ALLOCATION_CREATE_MAPPED_BIT;
		break;
	}

	VmaAllocationInfo resultInfo{};
	if (vmaCreateBuffer(device.GetAllocator(), &bufferInfo, &allocInfo, &m_Buffer, &m_Allocation, &resultInfo) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to allocate buffer '{}' ({} bytes)", desc.DebugName, desc.Size);
		m_Buffer = VK_NULL_HANDLE;
		return;
	}

	m_Mapped = resultInfo.pMappedData;
	device.SetObjectName(vk::ObjectType::eBuffer, reinterpret_cast<uint64>(m_Buffer), desc.DebugName);

	if (HasFlag(desc.Usage, BufferUsage::Storage))
	{
		m_BindlessIndex = device.GetBindless().AllocateBuffer(m_Buffer);
	}

	if (desc.InitialData)
	{
		if (m_Mapped)
		{
			Upload(desc.InitialData, desc.Size, 0);
		}
		else
		{
			// GPU-only: copy through a temporary staging buffer.
			BufferDesc stagingDesc;
			stagingDesc.Size = desc.Size;
			stagingDesc.Usage = BufferUsage::TransferSrc;
			stagingDesc.Memory = MemoryUsage::CPUToGPU;
			stagingDesc.InitialData = desc.InitialData;
			stagingDesc.DebugName = desc.DebugName + " (staging)";

			VulkanBuffer staging(device, stagingDesc);
			if (staging.IsValid())
			{
				const vk::Buffer src = staging.GetHandle();
				const vk::Buffer dst = m_Buffer;
				device.ImmediateSubmit([&](vk::raii::CommandBuffer& cmd)
				{
					cmd.copyBuffer(src, dst, vk::BufferCopy{ .srcOffset = 0, .dstOffset = 0, .size = desc.Size });
				});
			}
		}
	}
}

VulkanBuffer::~VulkanBuffer()
{
	if (m_Buffer == VK_NULL_HANDLE)
	{
		return;
	}

	VmaAllocator allocator = m_Device.GetAllocator();
	VkBuffer buffer = m_Buffer;
	VmaAllocation allocation = m_Allocation;
	VulkanDevice* owner = &m_Device;
	const uint32 bindlessIndex = m_BindlessIndex;

	m_Device.DeferDestroy([allocator, buffer, allocation, owner, bindlessIndex]()
	{
		owner->GetBindless().FreeBuffer(bindlessIndex);
		vmaDestroyBuffer(allocator, buffer, allocation);
	});
}

void VulkanBuffer::Upload(const void* data, DeviceSize size, DeviceSize offset)
{
	if (!m_Mapped)
	{
		CLOG_ERROR("[Vulkan] Upload() on non CPU-visible buffer '{}'", m_DebugName);
		return;
	}

	TNGINE_ASSERT(offset + size <= m_Size, "Buffer upload out of bounds");

	std::memcpy(static_cast<byte*>(m_Mapped) + offset, data, static_cast<size_t>(size));
	// No-op on HOST_COHERENT memory (the common case).
	vmaFlushAllocation(m_Device.GetAllocator(), m_Allocation, offset, size);
}

// ------------------------------------------------------------------------------------------------
// Texture
// ------------------------------------------------------------------------------------------------

VulkanTexture::VulkanTexture(VulkanDevice& device, const TextureDesc& desc)
	: m_Device(device), m_Desc(desc), m_Owned(true)
{
	m_DebugName = desc.DebugName;

	VkImageUsageFlags usage = 0;
	if (HasFlag(desc.Usage, TextureUsage::Sampled))      usage |= VK_IMAGE_USAGE_SAMPLED_BIT;
	if (HasFlag(desc.Usage, TextureUsage::Storage))      usage |= VK_IMAGE_USAGE_STORAGE_BIT;
	if (HasFlag(desc.Usage, TextureUsage::RenderTarget)) usage |= VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
	if (HasFlag(desc.Usage, TextureUsage::DepthStencil)) usage |= VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT;
	if (HasFlag(desc.Usage, TextureUsage::TransferSrc))  usage |= VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
	if (HasFlag(desc.Usage, TextureUsage::TransferDst))  usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;
	// Sampled textures / initial data are filled through copies.
	if (desc.InitialData || HasFlag(desc.Usage, TextureUsage::Sampled)) usage |= VK_IMAGE_USAGE_TRANSFER_DST_BIT;

	VkImageCreateInfo imageInfo{};
	imageInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
	imageInfo.imageType = desc.Type == TextureType::Texture3D ? VK_IMAGE_TYPE_3D : VK_IMAGE_TYPE_2D;
	imageInfo.format = static_cast<VkFormat>(ToVkFormat(desc.Format));
	imageInfo.extent = { desc.Width, desc.Height, desc.Type == TextureType::Texture3D ? desc.Depth : 1u };
	imageInfo.mipLevels = desc.MipLevels;
	imageInfo.arrayLayers = desc.Type == TextureType::TextureCube ? 6u * desc.ArrayLayers : desc.ArrayLayers;
	imageInfo.samples = VK_SAMPLE_COUNT_1_BIT;
	imageInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
	imageInfo.usage = usage;
	imageInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
	imageInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
	if (desc.Type == TextureType::TextureCube)
	{
		imageInfo.flags = VK_IMAGE_CREATE_CUBE_COMPATIBLE_BIT;
	}

	VmaAllocationCreateInfo allocInfo{};
	allocInfo.usage = VMA_MEMORY_USAGE_AUTO_PREFER_DEVICE;
	// Render targets benefit from their own allocation (driver compression, aliasing safety).
	if (usage & (VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT))
	{
		allocInfo.flags = VMA_ALLOCATION_CREATE_DEDICATED_MEMORY_BIT;
	}

	if (vmaCreateImage(device.GetAllocator(), &imageInfo, &allocInfo, &m_Image, &m_Allocation, nullptr) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to create texture '{}' ({}x{})", desc.DebugName, desc.Width, desc.Height);
		m_Image = VK_NULL_HANDLE;
		return;
	}

	device.SetObjectName(vk::ObjectType::eImage, reinterpret_cast<uint64>(m_Image), desc.DebugName);
	CreateView();

	if (m_View == VK_NULL_HANDLE)
	{
		return;
	}

	if (HasFlag(desc.Usage, TextureUsage::Sampled))
	{
		m_BindlessIndex = device.GetBindless().AllocateTexture(m_View);

		// Sampled textures always rest in SHADER_READ_ONLY so they can be sampled at any time.
		if (desc.InitialData)
		{
			device.UploadTexture(this, desc.InitialData, {});
		}
		else
		{
			device.TransitionTextureImmediate(*this, vk::ImageLayout::eShaderReadOnlyOptimal);
		}
	}
	else if (desc.InitialData)
	{
		device.UploadTexture(this, desc.InitialData, {});
	}
}

VulkanTexture::VulkanTexture(VulkanDevice& device, vk::Image image, const TextureDesc& desc)
	: m_Device(device), m_Desc(desc), m_Image(static_cast<VkImage>(image)), m_Owned(false)
{
	m_DebugName = desc.DebugName;
	device.SetObjectName(vk::ObjectType::eImage, reinterpret_cast<uint64>(m_Image), desc.DebugName);
	CreateView();
}

void VulkanTexture::CreateView()
{
	VkImageViewCreateInfo viewInfo{};
	viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
	viewInfo.image = m_Image;
	switch (m_Desc.Type)
	{
	case TextureType::Texture3D:   viewInfo.viewType = VK_IMAGE_VIEW_TYPE_3D; break;
	case TextureType::TextureCube: viewInfo.viewType = VK_IMAGE_VIEW_TYPE_CUBE; break;
	default:                       viewInfo.viewType = m_Desc.ArrayLayers > 1 ? VK_IMAGE_VIEW_TYPE_2D_ARRAY : VK_IMAGE_VIEW_TYPE_2D; break;
	}
	viewInfo.format = static_cast<VkFormat>(ToVkFormat(m_Desc.Format));
	viewInfo.subresourceRange.aspectMask = static_cast<VkImageAspectFlags>(GetAspect(m_Desc.Format));
	viewInfo.subresourceRange.baseMipLevel = 0;
	viewInfo.subresourceRange.levelCount = m_Desc.MipLevels;
	viewInfo.subresourceRange.baseArrayLayer = 0;
	viewInfo.subresourceRange.layerCount = m_Desc.Type == TextureType::TextureCube ? 6u * m_Desc.ArrayLayers : m_Desc.ArrayLayers;

	const DeviceDispatcher* disp = m_Device.GetDispatcher();
	if (disp->vkCreateImageView(static_cast<VkDevice>(*m_Device.GetDevice()), &viewInfo, nullptr, &m_View) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to create image view for '{}'", m_Desc.DebugName);
		m_View = VK_NULL_HANDLE;
	}
}

VulkanTexture::~VulkanTexture()
{
	const DeviceDispatcher* disp = m_Device.GetDispatcher();
	VkDevice device = static_cast<VkDevice>(*m_Device.GetDevice());
	VmaAllocator allocator = m_Device.GetAllocator();
	VkImageView view = m_View;
	VkImage image = m_Owned ? m_Image : VK_NULL_HANDLE;
	VmaAllocation allocation = m_Allocation;
	VulkanDevice* owner = &m_Device;
	const uint32 bindlessIndex = m_BindlessIndex;

	if (view == VK_NULL_HANDLE && image == VK_NULL_HANDLE)
	{
		return;
	}

	m_Device.DeferDestroy([disp, device, allocator, view, image, allocation, owner, bindlessIndex]()
	{
		// The slot is recycled only once no in-flight frame can sample it.
		owner->GetBindless().FreeTexture(bindlessIndex);

		if (view != VK_NULL_HANDLE)
		{
			disp->vkDestroyImageView(device, view, nullptr);
		}
		if (image != VK_NULL_HANDLE)
		{
			vmaDestroyImage(allocator, image, allocation);
		}
	});
}

// ------------------------------------------------------------------------------------------------
// Sampler
// ------------------------------------------------------------------------------------------------

namespace
{
	VkSamplerAddressMode ToVkAddress(AddressMode mode)
	{
		switch (mode)
		{
		case AddressMode::Repeat:         return VK_SAMPLER_ADDRESS_MODE_REPEAT;
		case AddressMode::MirroredRepeat: return VK_SAMPLER_ADDRESS_MODE_MIRRORED_REPEAT;
		case AddressMode::ClampToEdge:    return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		case AddressMode::ClampToBorder:  return VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
		}
		return VK_SAMPLER_ADDRESS_MODE_REPEAT;
	}

	VkFilter ToVkFilter(Filter filter)
	{
		return filter == Filter::Nearest ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
	}
}

VulkanSampler::VulkanSampler(VulkanDevice& device, const SamplerDesc& desc) : m_Device(device)
{
	m_DebugName = desc.DebugName;

	const RHICapabilities& caps = device.GetCapabilities();
	const bool anisotropy = desc.MaxAnisotropy > 1.0f && caps.SamplerAnisotropy;

	VkSamplerCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
	info.magFilter = ToVkFilter(desc.MagFilter);
	info.minFilter = ToVkFilter(desc.MinFilter);
	info.mipmapMode = desc.MipFilter == MipmapMode::Nearest ? VK_SAMPLER_MIPMAP_MODE_NEAREST : VK_SAMPLER_MIPMAP_MODE_LINEAR;
	info.addressModeU = ToVkAddress(desc.AddressU);
	info.addressModeV = ToVkAddress(desc.AddressV);
	info.addressModeW = ToVkAddress(desc.AddressW);
	info.anisotropyEnable = anisotropy ? VK_TRUE : VK_FALSE;
	info.maxAnisotropy = anisotropy ? std::min(desc.MaxAnisotropy, caps.MaxSamplerAnisotropy) : 1.0f;
	info.minLod = 0.0f;
	info.maxLod = VK_LOD_CLAMP_NONE;
	info.borderColor = VK_BORDER_COLOR_FLOAT_TRANSPARENT_BLACK;
	info.compareEnable = desc.CompareEnable ? VK_TRUE : VK_FALSE;
	info.compareOp = static_cast<VkCompareOp>(ToVk(desc.Compare));

	const DeviceDispatcher* disp = device.GetDispatcher();
	if (disp->vkCreateSampler(static_cast<VkDevice>(*device.GetDevice()), &info, nullptr, &m_Sampler) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to create sampler '{}'", desc.DebugName);
		m_Sampler = VK_NULL_HANDLE;
		return;
	}

	device.SetObjectName(vk::ObjectType::eSampler, reinterpret_cast<uint64>(m_Sampler), desc.DebugName);
	m_BindlessIndex = device.GetBindless().AllocateSampler(m_Sampler);
}

VulkanSampler::~VulkanSampler()
{
	if (m_Sampler == VK_NULL_HANDLE)
	{
		return;
	}

	const DeviceDispatcher* disp = m_Device.GetDispatcher();
	VkDevice device = static_cast<VkDevice>(*m_Device.GetDevice());
	VkSampler sampler = m_Sampler;
	VulkanDevice* owner = &m_Device;
	const uint32 index = m_BindlessIndex;

	m_Device.DeferDestroy([disp, device, sampler, owner, index]()
	{
		owner->GetBindless().FreeSampler(index);
		disp->vkDestroySampler(device, sampler, nullptr);
	});
}

// ------------------------------------------------------------------------------------------------
// Shader
// ------------------------------------------------------------------------------------------------

VulkanShader::VulkanShader(VulkanDevice& device, const ShaderDesc& desc)
	: m_Device(device), m_Stage(desc.Stage), m_EntryPoint(desc.EntryPoint)
{
	m_DebugName = desc.DebugName;

	if (desc.ByteCode.empty() || desc.ByteCode.size() % 4 != 0)
	{
		CLOG_ERROR("[Vulkan] shader '{}': invalid SPIR-V size ({} bytes)", desc.DebugName, desc.ByteCode.size());
		return;
	}

	VkShaderModuleCreateInfo info{};
	info.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
	info.codeSize = desc.ByteCode.size();
	info.pCode = reinterpret_cast<const uint32_t*>(desc.ByteCode.data());

	const DeviceDispatcher* disp = device.GetDispatcher();
	if (disp->vkCreateShaderModule(static_cast<VkDevice>(*device.GetDevice()), &info, nullptr, &m_Module) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to create shader module '{}'", desc.DebugName);
		m_Module = VK_NULL_HANDLE;
		return;
	}

	device.SetObjectName(vk::ObjectType::eShaderModule, reinterpret_cast<uint64>(m_Module), desc.DebugName);
}

VulkanShader::~VulkanShader()
{
	if (m_Module == VK_NULL_HANDLE)
	{
		return;
	}

	const DeviceDispatcher* disp = m_Device.GetDispatcher();
	VkDevice device = static_cast<VkDevice>(*m_Device.GetDevice());
	VkShaderModule module = m_Module;

	m_Device.DeferDestroy([disp, device, module]()
	{
		disp->vkDestroyShaderModule(device, module, nullptr);
	});
}

// ------------------------------------------------------------------------------------------------
// Graphics pipeline (dynamic rendering, dynamic viewport/scissor)
// ------------------------------------------------------------------------------------------------

VulkanPipeline::VulkanPipeline(VulkanDevice& device, const GraphicsPipelineDesc& desc)
	: m_Device(device), m_PushConstantSize(desc.PushConstantSize), m_VertexShader(desc.VertexShader), m_FragmentShader(desc.FragmentShader)
{
	m_DebugName = desc.DebugName;

	auto* vs = static_cast<VulkanShader*>(desc.VertexShader.get());
	auto* fs = static_cast<VulkanShader*>(desc.FragmentShader.get());

	if (!vs || !vs->IsValid())
	{
		CLOG_ERROR("[Vulkan] pipeline '{}': missing vertex shader", desc.DebugName);
		return;
	}

	if (desc.PushConstantSize > kPushConstantSize)
	{
		CLOG_ERROR("[Vulkan] pipeline '{}': PushConstantSize {} exceeds {}", desc.DebugName, desc.PushConstantSize, kPushConstantSize);
		return;
	}

	const DeviceDispatcher* disp = device.GetDispatcher();
	const VkDevice vkDevice = static_cast<VkDevice>(*device.GetDevice());

	// --- Stages ---
	std::vector<vk::PipelineShaderStageCreateInfo> stages;
	stages.push_back({ .stage = vk::ShaderStageFlagBits::eVertex, .module = vs->GetModule(), .pName = vs->GetEntryPoint().c_str() });
	if (fs && fs->IsValid())
	{
		stages.push_back({ .stage = vk::ShaderStageFlagBits::eFragment, .module = fs->GetModule(), .pName = fs->GetEntryPoint().c_str() });
	}

	// --- Vertex input ---
	std::vector<vk::VertexInputBindingDescription> bindings;
	for (const VertexBufferLayout& b : desc.Vertex.Buffers)
	{
		bindings.push_back({ .binding = b.Binding, .stride = b.Stride,
			.inputRate = b.InputRate == VertexInputRate::PerInstance ? vk::VertexInputRate::eInstance : vk::VertexInputRate::eVertex });
	}

	std::vector<vk::VertexInputAttributeDescription> attributes;
	for (const VertexAttribute& a : desc.Vertex.Attributes)
	{
		attributes.push_back({ .location = a.Location, .binding = a.Binding, .format = ToVkFormat(a.Format), .offset = a.Offset });
	}

	const vk::PipelineVertexInputStateCreateInfo vertexInput{
		.vertexBindingDescriptionCount = static_cast<uint32>(bindings.size()),
		.pVertexBindingDescriptions = bindings.data(),
		.vertexAttributeDescriptionCount = static_cast<uint32>(attributes.size()),
		.pVertexAttributeDescriptions = attributes.data()
	};

	const vk::PipelineInputAssemblyStateCreateInfo inputAssembly{ .topology = ToVk(desc.Topology) };
	const vk::PipelineViewportStateCreateInfo viewportState{ .viewportCount = 1, .scissorCount = 1 };

	const vk::PipelineRasterizationStateCreateInfo rasterizer{
		.polygonMode = ToVk(desc.Rasterizer.Polygon),
		.cullMode = ToVk(desc.Rasterizer.Cull),
		// The viewport is flipped (Y-up), so the winding keeps its GL/D3D meaning.
		.frontFace = desc.Rasterizer.Front == FrontFace::CounterClockWise ? vk::FrontFace::eCounterClockwise : vk::FrontFace::eClockwise,
		.depthBiasEnable = (desc.Rasterizer.DepthBiasConstant != 0.0f || desc.Rasterizer.DepthBiasSlope != 0.0f) ? vk::True : vk::False,
		.depthBiasConstantFactor = desc.Rasterizer.DepthBiasConstant,
		.depthBiasSlopeFactor = desc.Rasterizer.DepthBiasSlope,
		.lineWidth = desc.Rasterizer.LineWidth
	};

	const vk::PipelineMultisampleStateCreateInfo multisample{ .rasterizationSamples = vk::SampleCountFlagBits::e1 };

	const vk::PipelineDepthStencilStateCreateInfo depthStencil{
		.depthTestEnable = desc.Depth.TestEnable ? vk::True : vk::False,
		.depthWriteEnable = desc.Depth.WriteEnable ? vk::True : vk::False,
		.depthCompareOp = ToVk(desc.Depth.Compare)
	};

	vk::PipelineColorBlendAttachmentState blend{
		.blendEnable = vk::False,
		.colorWriteMask = vk::ColorComponentFlagBits::eR | vk::ColorComponentFlagBits::eG | vk::ColorComponentFlagBits::eB | vk::ColorComponentFlagBits::eA
	};

	switch (desc.Blend)
	{
	case BlendMode::Opaque:
		break;
	case BlendMode::AlphaBlend:
		blend.blendEnable = vk::True;
		blend.srcColorBlendFactor = vk::BlendFactor::eSrcAlpha;
		blend.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
		blend.colorBlendOp = vk::BlendOp::eAdd;
		blend.srcAlphaBlendFactor = vk::BlendFactor::eOne;
		blend.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
		blend.alphaBlendOp = vk::BlendOp::eAdd;
		break;
	case BlendMode::Additive:
		blend.blendEnable = vk::True;
		blend.srcColorBlendFactor = vk::BlendFactor::eOne;
		blend.dstColorBlendFactor = vk::BlendFactor::eOne;
		blend.colorBlendOp = vk::BlendOp::eAdd;
		blend.srcAlphaBlendFactor = vk::BlendFactor::eOne;
		blend.dstAlphaBlendFactor = vk::BlendFactor::eOne;
		blend.alphaBlendOp = vk::BlendOp::eAdd;
		break;
	case BlendMode::Premultiplied:
		blend.blendEnable = vk::True;
		blend.srcColorBlendFactor = vk::BlendFactor::eOne;
		blend.dstColorBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
		blend.colorBlendOp = vk::BlendOp::eAdd;
		blend.srcAlphaBlendFactor = vk::BlendFactor::eOne;
		blend.dstAlphaBlendFactor = vk::BlendFactor::eOneMinusSrcAlpha;
		blend.alphaBlendOp = vk::BlendOp::eAdd;
		break;
	}

	std::vector<vk::Format> colorFormats;
	for (RHIFormat format : desc.ColorFormats)
	{
		colorFormats.push_back(ToVkFormat(device.ResolveFormat(format)));
	}
	std::vector<vk::PipelineColorBlendAttachmentState> blendStates(colorFormats.size(), blend);

	const vk::PipelineColorBlendStateCreateInfo colorBlend{
		.attachmentCount = static_cast<uint32>(blendStates.size()),
		.pAttachments = blendStates.data()
	};

	const std::array<vk::DynamicState, 2> dynamicStates = { vk::DynamicState::eViewport, vk::DynamicState::eScissor };
	const vk::PipelineDynamicStateCreateInfo dynamicState{
		.dynamicStateCount = static_cast<uint32>(dynamicStates.size()),
		.pDynamicStates = dynamicStates.data()
	};

	const vk::Format depthFormat = ToVkFormat(desc.DepthFormat);
	const vk::PipelineRenderingCreateInfo renderingInfo{
		.colorAttachmentCount = static_cast<uint32>(colorFormats.size()),
		.pColorAttachmentFormats = colorFormats.data(),
		.depthAttachmentFormat = depthFormat,
		.stencilAttachmentFormat = HasStencil(desc.DepthFormat) ? depthFormat : vk::Format::eUndefined
	};

	const vk::GraphicsPipelineCreateInfo pipelineInfo{
		.pNext = &renderingInfo,
		.stageCount = static_cast<uint32>(stages.size()),
		.pStages = stages.data(),
		.pVertexInputState = &vertexInput,
		.pInputAssemblyState = &inputAssembly,
		.pViewportState = &viewportState,
		.pRasterizationState = &rasterizer,
		.pMultisampleState = &multisample,
		.pDepthStencilState = &depthStencil,
		.pColorBlendState = &colorBlend,
		.pDynamicState = &dynamicState,
		// Shared layout: bindless tables + push constants (see VulkanBindless).
		.layout = device.GetBindless().GetPipelineLayout()
	};

	const VkPipelineCache cache = static_cast<VkPipelineCache>(device.GetPipelineCache());
	const VkResult result = disp->vkCreateGraphicsPipelines(vkDevice, cache, 1,
		reinterpret_cast<const VkGraphicsPipelineCreateInfo*>(&pipelineInfo), nullptr, &m_Pipeline);

	if (result != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] pipeline '{}': creation failed ({})", desc.DebugName, vk::to_string(static_cast<vk::Result>(result)));
		m_Pipeline = VK_NULL_HANDLE;
		return;
	}

	device.SetObjectName(vk::ObjectType::ePipeline, reinterpret_cast<uint64>(m_Pipeline), desc.DebugName);
}

VulkanPipeline::~VulkanPipeline()
{
	const DeviceDispatcher* disp = m_Device.GetDispatcher();
	VkDevice device = static_cast<VkDevice>(*m_Device.GetDevice());
	VkPipeline pipeline = m_Pipeline;

	if (pipeline == VK_NULL_HANDLE)
	{
		return;
	}

	m_Device.DeferDestroy([disp, device, pipeline]()
	{
		disp->vkDestroyPipeline(device, pipeline, nullptr);
	});
}
