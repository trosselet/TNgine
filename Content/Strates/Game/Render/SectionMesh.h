#pragma once

#include <array>
#include <cstdint>
#include <vector>

#include <Game/Blocks/Block.h>

namespace Strates
{
	// One corner of a face, 12 bytes. Mirrored by Assets/Shaders/voxel.vert.
	struct VoxelVertex
	{
		std::uint32_t Place = 0;     // x, y, z in sixteenths of a cell (10 bits each), corner shade (2 bits)
		std::uint32_t Surface = 0;   // tile (10), u and v in sixteenths (5 each), face (3), flags (4)
		std::uint32_t Light = 0;     // sky light (8), block light (8), colour 5-6-5 (16)
	};
	static_assert(sizeof(VoxelVertex) == 12);

	enum VoxelFlags : std::uint32_t { VoxelSways = 1, VoxelWaves = 2, VoxelGlows = 4 };

	inline constexpr int kRenderPasses = 3;

	// The faces of a section: four vertices each, drawn with an index buffer shared by all of them.
	struct SectionMesh
	{
		std::array<std::vector<VoxelVertex>, kRenderPasses> Passes;

		std::vector<VoxelVertex>& Of(RenderPass pass) { return Passes[std::size_t(pass)]; }
		bool Empty() const { return Passes[0].empty() && Passes[1].empty() && Passes[2].empty(); }
		std::size_t VertexCount() const { return Passes[0].size() + Passes[1].size() + Passes[2].size(); }
	};

	constexpr std::uint16_t PackColor(float r, float g, float b)
	{
		return std::uint16_t(int(r * 31.0f + 0.5f) | (int(g * 63.0f + 0.5f) << 5) | (int(b * 31.0f + 0.5f) << 11));
	}
	inline glm::vec3 UnpackColor(std::uint16_t color) { return { float(color & 31) / 31.0f, float((color >> 5) & 63) / 63.0f, float(color >> 11) / 31.0f }; }
	inline constexpr std::uint16_t kWhite = 0xFFFF;
}
