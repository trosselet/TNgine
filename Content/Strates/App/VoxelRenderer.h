#pragma once

#include <unordered_map>

#include <RHI/RHI.h>
#include <Render/Shaders/ShaderLibrary.h>

#include <Game/Render/IVoxelRenderer.h>

namespace Strates
{
	// Draws the world with the engine's graphics layer (RHI), straight to the window: one light pass,
	// every light already in the vertices. Made for small graphics cards.
	class VoxelRenderer final : public IVoxelRenderer
	{
	public:
		VoxelRenderer(TNgine::RHIDevice& device, TNgine::ShaderLibrary& shaders);

		void SetTiles(const TileSet& tiles) override;
		void SetSection(const glm::ivec3& section, const SectionMesh& mesh) override;
		void Clear() override;
		void SetView(const FrameView& view) override { m_View = view; m_HasView = true; }
		void SetMap(const MapPicture& map) override { m_Map = map; m_HasMap = true; }
		std::uint32_t AddPicture(const std::vector<Pixel>& pixels, int size) override;
		VoxelStats Stats() const override { return m_Stats; }

		// Into the window, or into a texture of its format. False when the game has not given a view yet.
		// `alone`: without the map, that belongs to the interface.
		bool Render(TNgine::RHICommandList& cmd, TNgine::Extent2D size, TNgine::RHITexture* target = nullptr, bool alone = false);

	private:
		// Mirrors of Assets/Shaders/frame.glsl (std430).
		struct alignas(16) FrameData
		{
			glm::mat4 ViewProjection;          // from positions relative to the eye
			glm::mat4 InverseViewProjection;
			glm::vec4 Eye;                     // xyz, w: time
			glm::vec4 SunDirection;            // xyz, w: night
			glm::vec4 SunLight;                // rgb, w: fog start
			glm::vec4 SkyLight;                // rgb, w: fog end
			glm::vec4 Zenith;                  // rgb, w: underwater
			glm::vec4 Horizon;                 // rgb
		};
		struct PushConstants
		{
			glm::vec4 Origin;                  // of the section, from the eye
			glm::vec4 Extra;                   // outline: from one end to the other, w: breaking
			std::uint32_t Frame, Atlas, Sampler, Pass;
		};

		struct PartData                        // body.vert
		{
			glm::vec4 Center;                  // from the eye, w: tile
			glm::vec4 X, Y, Z;                 // half axes; w: sky light, lamp light, glow
			glm::vec4 Color;
		};
		struct Section
		{
			TNgine::Ref<TNgine::RHIBuffer> Vertices;
			std::uint32_t First[kRenderPasses] = {}, Count[kRenderPasses] = {};   // faces
		};
		struct PlaceHash
		{
			std::size_t operator()(const glm::ivec3& p) const { return std::hash<std::uint64_t>{}((std::uint64_t(std::uint32_t(p.x)) << 34) ^ (std::uint64_t(std::uint32_t(p.z)) << 4) ^ std::uint64_t(p.y)); }
		};

		void EnsureDepth(TNgine::Extent2D size);
		void EnsureIndices(std::uint32_t faces);
		void Collect(const glm::mat4& viewProjection);
		void DrawBodies(TNgine::RHICommandList& cmd, PushConstants& constants);
		void DrawMap(TNgine::RHICommandList& cmd, PushConstants& constants);
		// One of them for each frame in flight, written by the processor.
		TNgine::RHIBuffer* OfFrame(std::vector<TNgine::Ref<TNgine::RHIBuffer>>& all, std::size_t size, const char* name);
		void DrawPass(TNgine::RHICommandList& cmd, RenderPass pass, PushConstants& constants);

		TNgine::RHIDevice& m_Device;
		TNgine::Ref<TNgine::ReloadablePipeline> m_Passes[kRenderPasses], m_Sky, m_Outline, m_Creatures, m_Corner;
		TNgine::Ref<TNgine::RHITexture> m_Atlas, m_Depth;
		TNgine::Ref<TNgine::RHISampler> m_Sampler;
		TNgine::Ref<TNgine::RHIBuffer> m_Indices;
		std::uint32_t m_IndexedFaces = 0;
		std::vector<TNgine::Ref<TNgine::RHIBuffer>> m_Frames;
		std::vector<TNgine::Ref<TNgine::RHIBuffer>> m_Parts;   // one a frame in flight
		std::vector<TNgine::Ref<TNgine::RHIBuffer>> m_Maps;
		std::vector<TNgine::Ref<TNgine::RHITexture>> m_Pictures;

		std::unordered_map<glm::ivec3, Section, PlaceHash> m_Sections;
		struct Visible { const Section* What; glm::vec3 Origin; float Distance; };
		std::vector<Visible> m_Visible;
		FrameView m_View;
		MapPicture m_Map;
		bool m_HasView = false, m_HasMap = false;
		VoxelStats m_Stats;
	};
}
