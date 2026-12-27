#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>

#include <glm/glm.hpp>

namespace Strates
{
	using BlockId = std::uint16_t;
	using ItemId = std::uint16_t;

	inline constexpr BlockId kAir = 0;

	// The world is made of columns, each a stack of cubic sections of 32 cells a side.
	inline constexpr int kSectionBits = 5;
	inline constexpr int kSectionSize = 1 << kSectionBits;
	inline constexpr int kSectionMask = kSectionSize - 1;
	inline constexpr int kSectionVolume = kSectionSize * kSectionSize * kSectionSize;
	inline constexpr int kSectionsHigh = 4;
	inline constexpr int kWorldHeight = kSectionSize * kSectionsHigh;
	inline constexpr int kSeaLevel = 40;
	inline constexpr int kMaxLight = 15;

	// Inside a section: along X, then Z, then Y (a horizontal layer is contiguous).
	constexpr int CellIndex(int x, int y, int z) { return x | (z << kSectionBits) | (y << (2 * kSectionBits)); }

	struct ColumnPos
	{
		int X = 0, Z = 0;
		constexpr bool operator==(const ColumnPos&) const = default;
		static constexpr ColumnPos Of(int blockX, int blockZ) { return { blockX >> kSectionBits, blockZ >> kSectionBits }; }
		static ColumnPos Of(const glm::ivec3& block) { return Of(block.x, block.z); }
	};

	struct ColumnPosHash
	{
		std::size_t operator()(const ColumnPos& p) const
		{
			return std::hash<std::uint64_t>{}((std::uint64_t(std::uint32_t(p.X)) << 32) | std::uint32_t(p.Z));
		}
	};

	enum class Face : std::uint8_t { East, West, Up, Down, South, North, None };   // +X -X +Y -Y +Z -Z
	inline constexpr int kFaces = 6;

	inline const glm::ivec3& FaceNormal(int face)
	{
		static const glm::ivec3 normals[kFaces] = { { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } };
		return normals[face];
	}
	inline const glm::ivec3& FaceNormal(Face face) { return FaceNormal(static_cast<int>(face)); }

	inline glm::ivec3 BlockAt(const glm::vec3& p) { return glm::ivec3(glm::floor(p)); }
}
