#include "TileSet.h"

#include <stdexcept>

#include "TilePainter.h"

namespace Strates
{
	TileSet::TileSet(std::uint32_t seed) : m_Seed(seed) {}

	std::uint16_t TileSet::Index(const std::string& name)
	{
		const auto [it, added] = m_ByName.emplace(name, std::uint16_t(m_Tiles.size()));
		if (added)
		{
			if (m_Tiles.size() >= std::size_t(kTilesPerRow * kTilesPerRow)) throw std::runtime_error("the tile set is full");
			m_Tiles.push_back(PaintTile(name, m_Seed));
		}
		return it->second;
	}

	std::vector<std::vector<Pixel>> TileSet::BuildAtlas() const
	{
		std::vector<std::vector<Pixel>> levels(kTileLevels);
		levels[0].resize(std::size_t(kAtlasSize) * kAtlasSize);
		for (std::size_t i = 0; i < m_Tiles.size(); ++i)
		{
			const int left = int(i) % kTilesPerRow * kTileSize, top = int(i) / kTilesPerRow * kTileSize;
			for (int y = 0; y < kTileSize; ++y)
				for (int x = 0; x < kTileSize; ++x)
					levels[0][std::size_t(top + y) * kAtlasSize + left + x] = m_Tiles[i][std::size_t(y) * kTileSize + x];
		}
		for (int level = 1; level < kTileLevels; ++level)
		{
			const int size = kAtlasSize >> level, from = size * 2;
			levels[level].resize(std::size_t(size) * size);
			for (int y = 0; y < size; ++y)
				for (int x = 0; x < size; ++x)
				{
					// Colours weighted by their alpha: the holes of the leaves do not darken them.
					int r = 0, g = 0, b = 0, a = 0;
					for (int k = 0; k < 4; ++k)
					{
						const Pixel& p = levels[level - 1][std::size_t(y * 2 + k / 2) * from + x * 2 + k % 2];
						r += p.R * p.A; g += p.G * p.A; b += p.B * p.A; a += p.A;
					}
					if (a > 0) levels[level][std::size_t(y) * size + x] = { std::uint8_t(r / a), std::uint8_t(g / a), std::uint8_t(b / a), std::uint8_t(a / 4) };
					else levels[level][std::size_t(y) * size + x] = { 0, 0, 0, 0 };
				}
		}
		return levels;
	}
}
