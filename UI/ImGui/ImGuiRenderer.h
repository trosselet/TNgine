#ifndef IMGUI_RENDERER_H__INCLUDED
#define IMGUI_RENDERER_H__INCLUDED

#include <vector>

#include <imgui.h>

#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>

namespace TNgine::UI
{
	// ImTextureID for an engine texture (bindless index): ImGui::Image(UI::ToImTextureID(tex), size)
	inline ImTextureID ToImTextureID(const RHITexture* texture)
	{
		return texture ? static_cast<ImTextureID>(texture->GetBindlessIndex()) : ImTextureID_Invalid;
	}

	// Renders Dear ImGui draw data through the RHI only: it runs unchanged on every
	// graphics backend. Textures (font atlas, user images) are plain bindless RHI
	// textures; ImTextureID is the bindless index. Supports ImGui's dynamic texture
	// protocol (ImGuiBackendFlags_RendererHasTextures) for incremental font updates.
	class ImGuiRenderer
	{
	public:
		ImGuiRenderer(RHIDevice& device, ShaderLibrary& shaders);
		~ImGuiRenderer();

		ImGuiRenderer(const ImGuiRenderer&) = delete;
		ImGuiRenderer& operator=(const ImGuiRenderer&) = delete;

		// Records a pass that draws on top of the current back buffer (LoadOp::Load).
		void Render(ImDrawData* drawData, RHICommandList& cmd);

	private:
		struct FrameBuffers
		{
			Ref<RHIBuffer> Vertices;
			Ref<RHIBuffer> Indices;
		};

		struct PushConstants
		{
			float Scale[2];
			float Translate[2];
			uint32 Texture;
			uint32 Sampler;
			uint32 Flags;
			uint32 Padding;
		};

		void UpdateTexture(ImTextureData* texture);
		void DestroyTexture(ImTextureData* texture);
		void EnsureCapacity(FrameBuffers& buffers, size_t vertexCount, size_t indexCount);
		void SetupRenderState(ImDrawData* drawData, RHICommandList& cmd, FrameBuffers& buffers, uint32 fbWidth, uint32 fbHeight);

	private:
		RHIDevice& m_Device;
		Ref<ReloadablePipeline> m_Pipeline;
		Ref<RHISampler> m_Sampler;
		Ref<RHISampler> m_SamplerNearest;
		std::vector<FrameBuffers> m_Frames;
		PushConstants m_Constants{};
	};
}

#endif // !IMGUI_RENDERER_H__INCLUDED
