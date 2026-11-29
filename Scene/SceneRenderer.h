#ifndef SCENE_RENDERER_H__INCLUDED
#define SCENE_RENDERER_H__INCLUDED

#include <vector>

#include <glm/glm.hpp>

#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>

#include "Scene.h"

namespace TNgine
{
	struct SceneRenderSettings
	{
		glm::vec4 ClearColor = { 0.05f, 0.06f, 0.09f, 1.0f };   // linear

		// Editor / debug cameras can bypass the scene's primary camera.
		bool OverrideCamera = false;
		glm::mat4 View = glm::mat4(1.0f);
		glm::mat4 Projection = glm::mat4(1.0f);
		glm::vec3 CameraPosition = { 0.0f, 0.0f, 0.0f };
	};

	struct SceneRenderStats
	{
		uint32 DrawCalls = 0;
		uint32 Entities = 0;
	};

	// Draws every (Transform + MeshRenderer) entity of a Scene.
	// Per-frame data (camera, light) and per-object data (matrices, colour, texture)
	// live in bindless storage buffers; each draw only pushes three indices.
	class SceneRenderer
	{
	public:
		SceneRenderer(RHIDevice& device, ShaderLibrary& shaders);

		// target == nullptr: current back buffer. size: render target size in pixels.
		void Render(Scene& scene, RHICommandList& cmd, RHITexture* target, Extent2D size, const SceneRenderSettings& settings = {});

		const SceneRenderStats& GetStats() const { return m_Stats; }

	private:
		// Mirrors of the GLSL structs in Shaders/Engine/mesh.glsl (std430).
		struct alignas(16) FrameData
		{
			glm::mat4 ViewProjection;
			glm::vec4 CameraPosition;
			glm::vec4 LightDirection;   // xyz: direction the light travels, w: intensity
			glm::vec4 LightColor;       // rgb: colour, a: ambient
		};

		struct alignas(16) ObjectData
		{
			glm::mat4 Model;
			glm::mat4 Normal;           // inverse-transpose of Model (upper 3x3 used)
			glm::vec4 Color;
			glm::uvec4 Material;        // x: texture, y: sampler
		};

		struct PushConstants
		{
			uint32 FrameBuffer;
			uint32 ObjectBuffer;
			uint32 ObjectIndex;
			uint32 Padding;
		};

		struct FrameResources
		{
			Ref<RHIBuffer> Frame;
			Ref<RHIBuffer> Objects;
			uint32 ObjectCapacity = 0;
		};

		void EnsureDepth(Extent2D size);
		void EnsureObjectCapacity(FrameResources& frame, uint32 count);

	private:
		RHIDevice& m_Device;
		Ref<ReloadablePipeline> m_Pipeline;
		Ref<RHISampler> m_Sampler;
		Ref<RHITexture> m_Depth;
		std::vector<FrameResources> m_Frames;
		std::vector<ObjectData> m_Objects;
		SceneRenderStats m_Stats;
	};
}

#endif // !SCENE_RENDERER_H__INCLUDED
