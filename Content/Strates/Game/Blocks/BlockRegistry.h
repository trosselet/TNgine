#pragma once

#include <memory>
#include <string_view>
#include <unordered_map>
#include <vector>

#include "Block.h"

namespace Strates
{
	class TileSet;

	// Every kind of block, by number (cells) and by key (code, saves).
	class BlockRegistry
	{
	public:
		template<typename T, typename... Args>
		Block& Add(Args&&... args) { return Insert(std::make_unique<T>(std::forward<Args>(args)...)); }

		// Once every block is there: gives its tiles their numbers and builds the traits table.
		void Freeze(TileSet& tiles);

		const Block& Get(BlockId id) const { return *m_Blocks[id < m_Blocks.size() ? id : 0]; }
		const BlockTraits& Traits(BlockId id) const { return m_Traits[id]; }
		const BlockTraits* TraitsTable() const { return m_Traits.data(); }
		BlockId Find(std::string_view key) const;   // kAir when unknown
		std::size_t Count() const { return m_Blocks.size(); }

	private:
		Block& Insert(std::unique_ptr<Block> block);

		std::vector<std::unique_ptr<Block>> m_Blocks;
		std::vector<BlockTraits> m_Traits;
		std::unordered_map<std::string, BlockId> m_ByKey;
	};
}
