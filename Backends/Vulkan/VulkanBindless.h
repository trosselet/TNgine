#ifndef VULKAN_BINDLESS_H__INCLUDED
#define VULKAN_BINDLESS_H__INCLUDED

#include <vector>

#include "VulkanCommon.h"

namespace TNgine::Vulkan
{
	// Global descriptor set shared by every pipeline:
	//   set 0, binding 0: texture2D tngTextures[]   (sampled images)
	//   set 0, binding 1: sampler   tngSamplers[]
	//   set 0, binding 2: storage buffers (per-frame data, per-object data, ...)
	// plus kPushConstantSize bytes of push constants, all stages.
	//
	// Uses descriptor indexing (core Vulkan 1.2): partially bound + update-after-bind,
	// so slots can be written while frames using other slots are in flight.
	class VulkanBindless
	{
	public:
		bool Initialize(const vk::raii::Device& device, uint32 maxTextures, uint32 maxSamplers, uint32 maxBuffers);

		uint32 AllocateTexture(vk::ImageView view);
		uint32 AllocateSampler(vk::Sampler sampler);
		uint32 AllocateBuffer(vk::Buffer buffer);

		// Must only be called once no in-flight frame can use the slot (deferred by the device).
		void FreeTexture(uint32 index);
		void FreeSampler(uint32 index);
		void FreeBuffer(uint32 index);

		vk::DescriptorSet GetSet() const { return m_Set; }
		vk::PipelineLayout GetPipelineLayout() const { return *m_PipelineLayout; }
		uint32 GetMaxTextures() const { return m_MaxTextures; }
		uint32 GetMaxSamplers() const { return m_MaxSamplers; }

	private:
		struct SlotAllocator
		{
			uint32 Next = 0;
			uint32 Capacity = 0;
			std::vector<uint32> FreeList;

			uint32 Allocate();
			void Free(uint32 index) { FreeList.push_back(index); }
		};

	private:
		const vk::raii::Device* m_Device = nullptr;
		vk::raii::DescriptorSetLayout m_SetLayout = nullptr;
		vk::raii::DescriptorPool m_Pool = nullptr;
		vk::raii::PipelineLayout m_PipelineLayout = nullptr;
		vk::DescriptorSet m_Set; // freed with the pool

		uint32 m_MaxTextures = 0;
		uint32 m_MaxSamplers = 0;
		uint32 m_MaxBuffers = 0;
		SlotAllocator m_Textures;
		SlotAllocator m_Samplers;
		SlotAllocator m_Buffers;
	};
}

#endif // !VULKAN_BINDLESS_H__INCLUDED
