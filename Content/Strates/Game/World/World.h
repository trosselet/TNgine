#pragma once

#include <functional>
#include <unordered_map>

#include <Game/Blocks/BlockRegistry.h>

#include "LightBuilder.h"

namespace Strates
{
	// A column in memory and what still has to be done for it (WorldStreamer).
	struct Column
	{
		ColumnData Data;
		bool Generated = false;
		bool Modified = false;              // differs from what was generated or saved: to save
		bool LightDirty = true, LightBusy = false, Lit = false;
		std::array<bool, kSectionsHigh> MeshDirty = { true, true, true, true };
		std::array<bool, kSectionsHigh> MeshBusy = {};
		bool Urgent = false;                // changed by the player: before the loading
	};

	// The blocks of the world, as the game sees them. Main thread only.
	class World
	{
	public:
		explicit World(const BlockRegistry& blocks) : m_Blocks(blocks) {}

		const BlockRegistry& Blocks() const { return m_Blocks; }

		// ---- Reading: outside what is loaded, nothing (kAir) ----
		BlockId GetBlock(const glm::ivec3& at) const;
		std::uint8_t GetMeta(const glm::ivec3& at) const;
		std::uint8_t GetLight(const glm::ivec3& at) const;   // sky << 4 | block
		const Block& BlockAt(const glm::ivec3& at) const { return m_Blocks.Get(GetBlock(at)); }
		const BlockTraits& TraitsAt(const glm::ivec3& at) const { return m_Blocks.Traits(GetBlock(at)); }
		bool IsLoaded(const glm::ivec3& at) const;

		// ---- Changing ----
		// Puts a block and tells its neighbours. False when the place is not loaded.
		bool SetBlock(const glm::ivec3& at, BlockId block, std::uint8_t meta = 0);
		// Removes a block as if it were mined: OnBroken gets what it leaves, unless it is wasted.
		void Break(const glm::ivec3& at, bool wasted = false);
		std::function<void(const glm::ivec3& at, const Block& block)> OnRemoved;   // every one, wasted or not
		std::function<void(const BrokenBlock& broken, const Block& block)> OnBroken;

		// ---- Columns (streaming) ----
		Column* Find(ColumnPos at);
		const Column* Find(ColumnPos at) const;
		Column& Add(ColumnPos at) { return m_Columns[at]; }
		void Remove(ColumnPos at) { m_Columns.erase(at); }
		std::unordered_map<ColumnPos, Column, ColumnPosHash>& Columns() { return m_Columns; }
		// The column and its neighbours when `ready` holds for all nine.
		bool Neighbourhood(ColumnPos at, bool Column::* ready, ColumnNeighbourhood& out) const;
		// The meshes that show a cell are to be made again.
		void TouchMesh(const glm::ivec3& at);

	private:
		const BlockRegistry& m_Blocks;
		std::unordered_map<ColumnPos, Column, ColumnPosHash> m_Columns;
	};
}
