#ifndef UI_RENDERER_H__INCLUDED
#define UI_RENDERER_H__INCLUDED

#include <vector>

#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>

#include "DrawList.h"

namespace TNgine::UI
{
	// Draws a DrawList on top of the back buffer, RHI only (works on every backend).
	class UIRenderer
	{
	public:
		UIRenderer(RHIDevice& device, ShaderLibrary& shaders);

		void Render(const DrawList& drawList, RHICommandList& cmd);

	private:
		struct FrameBuffers
		{
			Ref<RHIBuffer> Vertices;
			Ref<RHIBuffer> Indices;
		};

		struct PushConstants
		{
			float32 ScreenSize[2];
			uint32 Sampler;
			uint32 Flags;
		};

	private:
		RHIDevice& m_Device;
		Ref<ReloadablePipeline> m_Pipeline;
		Ref<RHISampler> m_Sampler;
		std::vector<FrameBuffers> m_Frames;
	};
}

#endif // !UI_RENDERER_H__INCLUDED
