#include "BlockRegistry.h"

#include <stdexcept>

#include <Game/Render/TileSet.h>

namespace Strates
{
	Block& BlockRegistry::Insert(std::unique_ptr<Block> block)
	{
		if (!m_ByKey.emplace(block->Key(), BlockId(m_Blocks.size())).second) throw std::runtime_error("two blocks are called " + block->Key());
		block->m_Id = BlockId(m_Blocks.size());
		m_Blocks.push_back(std::move(block));
		return *m_Blocks.back();
	}

	void BlockRegistry::Freeze(TileSet& tiles)
	{
		m_Traits.clear();
		for (auto& block : m_Blocks)
		{
			for (std::size_t face = 0; face < kFaces; ++face)
			{
				if (!block->m_TileNames[face].empty()) block->m_Traits.Tiles[face] = tiles.Index(block->m_TileNames[face]);
			}
			block->FindTiles(tiles);
			m_Traits.push_back(block->m_Traits);
		}
	}

	BlockId BlockRegistry::Find(std::string_view key) const
	{
		const auto it = m_ByKey.find(std::string(key));
		return it != m_ByKey.end() ? it->second : kAir;
	}
}
