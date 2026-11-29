#include "VulkanBindless.h"

using namespace TNgine;
using namespace TNgine::Vulkan;

namespace
{
	constexpr uint32 kTextureBinding = 0;
	constexpr uint32 kSamplerBinding = 1;
	constexpr uint32 kBufferBinding = 2;
}

uint32 VulkanBindless::SlotAllocator::Allocate()
{
	if (!FreeList.empty())
	{
		const uint32 index = FreeList.back();
		FreeList.pop_back();
		return index;
	}

	if (Next >= Capacity)
	{
		return InvalidBindlessIndex;
	}

	return Next++;
}

bool VulkanBindless::Initialize(const vk::raii::Device& device, uint32 maxTextures, uint32 maxSamplers, uint32 maxBuffers)
{
	m_Device = &device;
	m_MaxTextures = maxTextures;
	m_MaxSamplers = maxSamplers;
	m_MaxBuffers = maxBuffers;
	m_Textures.Capacity = maxTextures;
	m_Samplers.Capacity = maxSamplers;
	m_Buffers.Capacity = maxBuffers;

	const std::array<vk::DescriptorSetLayoutBinding, 3> bindings = {
		vk::DescriptorSetLayoutBinding{
			.binding = kTextureBinding,
			.descriptorType = vk::DescriptorType::eSampledImage,
			.descriptorCount = maxTextures,
			.stageFlags = vk::ShaderStageFlagBits::eAll
		},
		vk::DescriptorSetLayoutBinding{
			.binding = kSamplerBinding,
			.descriptorType = vk::DescriptorType::eSampler,
			.descriptorCount = maxSamplers,
			.stageFlags = vk::ShaderStageFlagBits::eAll
		},
		vk::DescriptorSetLayoutBinding{
			.binding = kBufferBinding,
			.descriptorType = vk::DescriptorType::eStorageBuffer,
			.descriptorCount = maxBuffers,
			.stageFlags = vk::ShaderStageFlagBits::eAll
		}
	};

	const vk::DescriptorBindingFlags bindingFlags =
		vk::DescriptorBindingFlagBits::ePartiallyBound |
		vk::DescriptorBindingFlagBits::eUpdateAfterBind |
		vk::DescriptorBindingFlagBits::eUpdateUnusedWhilePending;

	const std::array<vk::DescriptorBindingFlags, 3> flags = { bindingFlags, bindingFlags, bindingFlags };

	const vk::DescriptorSetLayoutBindingFlagsCreateInfo flagsInfo{
		.bindingCount = static_cast<uint32>(flags.size()),
		.pBindingFlags = flags.data()
	};

	m_SetLayout = vk::raii::DescriptorSetLayout(device, vk::DescriptorSetLayoutCreateInfo{
		.pNext = &flagsInfo,
		.flags = vk::DescriptorSetLayoutCreateFlagBits::eUpdateAfterBindPool,
		.bindingCount = static_cast<uint32>(bindings.size()),
		.pBindings = bindings.data()
	});

	const std::array<vk::DescriptorPoolSize, 3> poolSizes = {
		vk::DescriptorPoolSize{ .type = vk::DescriptorType::eSampledImage, .descriptorCount = maxTextures },
		vk::DescriptorPoolSize{ .type = vk::DescriptorType::eSampler, .descriptorCount = maxSamplers },
		vk::DescriptorPoolSize{ .type = vk::DescriptorType::eStorageBuffer, .descriptorCount = maxBuffers }
	};

	m_Pool = vk::raii::DescriptorPool(device, vk::DescriptorPoolCreateInfo{
		.flags = vk::DescriptorPoolCreateFlagBits::eUpdateAfterBind,
		.maxSets = 1,
		.poolSizeCount = static_cast<uint32>(poolSizes.size()),
		.pPoolSizes = poolSizes.data()
	});

	const VkDescriptorSetLayout layout = static_cast<VkDescriptorSetLayout>(*m_SetLayout);
	VkDescriptorSetAllocateInfo allocInfo{};
	allocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
	allocInfo.descriptorPool = static_cast<VkDescriptorPool>(*m_Pool);
	allocInfo.descriptorSetCount = 1;
	allocInfo.pSetLayouts = &layout;

	VkDescriptorSet set = VK_NULL_HANDLE;
	if (device.getDispatcher()->vkAllocateDescriptorSets(static_cast<VkDevice>(*device), &allocInfo, &set) != VK_SUCCESS)
	{
		CLOG_ERROR("[Vulkan] failed to allocate the bindless descriptor set");
		return false;
	}
	m_Set = set;

	const vk::PushConstantRange pushRange{
		.stageFlags = vk::ShaderStageFlagBits::eAll,
		.offset = 0,
		.size = kPushConstantSize
	};

	const vk::DescriptorSetLayout setLayout = *m_SetLayout;
	m_PipelineLayout = vk::raii::PipelineLayout(device, vk::PipelineLayoutCreateInfo{
		.setLayoutCount = 1,
		.pSetLayouts = &setLayout,
		.pushConstantRangeCount = 1,
		.pPushConstantRanges = &pushRange
	});

	return true;
}

uint32 VulkanBindless::AllocateTexture(vk::ImageView view)
{
	const uint32 index = m_Textures.Allocate();
	if (index == InvalidBindlessIndex)
	{
		CLOG_ERROR("[Vulkan] bindless texture table full ({} slots)", m_MaxTextures);
		return index;
	}

	const vk::DescriptorImageInfo imageInfo{
		.imageView = view,
		.imageLayout = vk::ImageLayout::eShaderReadOnlyOptimal
	};

	m_Device->updateDescriptorSets(vk::WriteDescriptorSet{
		.dstSet = m_Set,
		.dstBinding = kTextureBinding,
		.dstArrayElement = index,
		.descriptorCount = 1,
		.descriptorType = vk::DescriptorType::eSampledImage,
		.pImageInfo = &imageInfo
	}, {});

	return index;
}

uint32 VulkanBindless::AllocateSampler(vk::Sampler sampler)
{
	const uint32 index = m_Samplers.Allocate();
	if (index == InvalidBindlessIndex)
	{
		CLOG_ERROR("[Vulkan] bindless sampler table full ({} slots)", m_MaxSamplers);
		return index;
	}

	const vk::DescriptorImageInfo samplerInfo{ .sampler = sampler };

	m_Device->updateDescriptorSets(vk::WriteDescriptorSet{
		.dstSet = m_Set,
		.dstBinding = kSamplerBinding,
		.dstArrayElement = index,
		.descriptorCount = 1,
		.descriptorType = vk::DescriptorType::eSampler,
		.pImageInfo = &samplerInfo
	}, {});

	return index;
}

uint32 VulkanBindless::AllocateBuffer(vk::Buffer buffer)
{
	const uint32 index = m_Buffers.Allocate();
	if (index == InvalidBindlessIndex)
	{
		CLOG_ERROR("[Vulkan] bindless buffer table full ({} slots)", m_MaxBuffers);
		return index;
	}

	const vk::DescriptorBufferInfo bufferInfo{ .buffer = buffer, .offset = 0, .range = VK_WHOLE_SIZE };

	m_Device->updateDescriptorSets(vk::WriteDescriptorSet{
		.dstSet = m_Set,
		.dstBinding = kBufferBinding,
		.dstArrayElement = index,
		.descriptorCount = 1,
		.descriptorType = vk::DescriptorType::eStorageBuffer,
		.pBufferInfo = &bufferInfo
	}, {});

	return index;
}

void VulkanBindless::FreeBuffer(uint32 index)
{
	if (index != InvalidBindlessIndex)
	{
		m_Buffers.Free(index);
	}
}

void VulkanBindless::FreeTexture(uint32 index)
{
	if (index != InvalidBindlessIndex)
	{
		m_Textures.Free(index);
	}
}

void VulkanBindless::FreeSampler(uint32 index)
{
	if (index != InvalidBindlessIndex)
	{
		m_Samplers.Free(index);
	}
}
