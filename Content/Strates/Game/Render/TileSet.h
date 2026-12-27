#pragma once

#include <array>
#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace Strates
{
	inline constexpr int kTileSize = 32;         // pixels
	inline constexpr int kTilesPerRow = 16;
	inline constexpr int kAtlasSize = kTileSize * kTilesPerRow;
	inline constexpr int kTileLevels = 6;        // 32 .. 1 pixel: a tile never blends with the next one

	struct Pixel { std::uint8_t R = 0, G = 0, B = 0, A = 255; };
	using TilePixels = std::array<Pixel, kTileSize * kTileSize>;

	// The pictures of the blocks, painted by code (TilePainter), in one square texture.
	class TileSet
	{
	public:
		explicit TileSet(std::uint32_t seed = 7);

		// Number of a tile, painted on first use.
		std::uint16_t Index(const std::string& name);
		const TilePixels& Pixels(std::uint16_t tile) const { return m_Tiles[tile]; }
		std::size_t Count() const { return m_Tiles.size(); }

		// The texture and its smaller levels, RGBA.
		std::vector<std::vector<Pixel>> BuildAtlas() const;


	private:
		std::uint32_t m_Seed;
		std::vector<TilePixels> m_Tiles;
		std::unordered_map<std::string, std::uint16_t> m_ByName;
	};
}
