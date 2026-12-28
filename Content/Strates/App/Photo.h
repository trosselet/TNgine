#pragma once

#include <string>

#include <RHI/RHI.h>
#include <UI/Native/DrawList.h>

#include "VoxelRenderer.h"

namespace Strates
{
	// A picture of the game, written as a .bmp file.
	class Photo
	{
	public:
		Photo(TNgine::RHIDevice& device, TNgine::ShaderLibrary& shaders) : m_Device(device), m_Shaders(shaders) {}

		// While a frame is recorded: draws the world once more into a texture, and the interface over it
		// when there is one.
		void Take(TNgine::RHICommandList& cmd, VoxelRenderer& world, const TNgine::UI::DrawList* interface_, TNgine::Extent2D size);
		// Between two frames: writes what Take drew. False when there is nothing to write or it failed.
		bool Write(const std::string& path);
		bool IsPending() const { return m_Image != nullptr; }

	private:
		void DrawInterface(TNgine::RHICommandList& cmd, const TNgine::UI::DrawList& list, TNgine::Extent2D size, bool alone);

		TNgine::RHIDevice& m_Device;
		TNgine::ShaderLibrary& m_Shaders;
		TNgine::Ref<TNgine::RHITexture> m_Image;
		TNgine::Ref<TNgine::ReloadablePipeline> m_Pipeline;
		TNgine::Ref<TNgine::RHISampler> m_Sampler;
		TNgine::Ref<TNgine::RHIBuffer> m_Vertices, m_Indices;
	};
}
