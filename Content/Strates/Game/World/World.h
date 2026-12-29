#pragma once

#include <functional>
#include <queue>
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
		std::array<bool, kSectionsHigh> MeshDirty = [] { std::array<bool, kSectionsHigh> all; all.fill(true); return all; }();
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
		// How far up it is solid in that cell, 0..1.
		float TopOf(const glm::ivec3& at) const;
		// What fills that cell, 0..1 within it (solid or not).
		BoxList BoxesAt(const glm::ivec3& at) const;
		bool IsLoaded(const glm::ivec3& at) const;
		// How high the highest thing is that stops what falls from the sky there: ground, roof, leaves, glass,
		// water. The top of the world where nothing is loaded.
		float RoofOver(int x, int z) const;
		glm::vec3 PlantsAt(int x, int z) const;             // the colour the climate gives them there

		// ---- Changing ----
		// Puts a block and tells its neighbours. False when the place is not loaded.
		bool SetBlock(const glm::ivec3& at, BlockId block, std::uint8_t meta = 0);
		// Removes a block as if it were mined: OnBroken gets what it leaves, unless it is wasted.
		void Break(const glm::ivec3& at, bool wasted = false);
		std::function<void(const glm::ivec3& at, const Block& block)> OnPut;       // every change, once made
		std::function<void(const glm::ivec3& at, const Block& block)> OnRemoved;   // every one, wasted or not
		std::function<void(const BrokenBlock& broken, const Block& block)> OnBroken;

		// ---- What happens a little later ----
		// Block::OnWake for whatever is there then. Asked twice: the sooner one.
		void Wake(const glm::ivec3& at, float seconds);
		void Forget(const glm::ivec3& at) { m_Waking.erase(KeyOf(at)); }
		void ForgetAll() { m_Waking.clear(); m_Queue = {}; }
		void Advance(float dt);
		std::size_t Waking() const { return m_Waking.size(); }
		std::function<bool(const glm::ivec3& at)> Occupied;   // someone is in that cell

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
		void Relight(const glm::ivec3& at, Column& column, const BlockTraits& traits);

		struct Alarm { double When; glm::ivec3 At; bool operator>(const Alarm& other) const { return When > other.When; } };
		static std::uint64_t KeyOf(const glm::ivec3& at) { return (std::uint64_t(std::uint32_t(at.x) & 0xFFFFFFFu) << 36) | (std::uint64_t(std::uint32_t(at.z) & 0xFFFFFFFu) << 8) | std::uint64_t(at.y & 0xFF); }

		const BlockRegistry& m_Blocks;
		std::unordered_map<ColumnPos, Column, ColumnPosHash> m_Columns;
		double m_Now = 0.0;
		std::unordered_map<std::uint64_t, double> m_Waking;   // when each cell is to wake
		std::priority_queue<Alarm, std::vector<Alarm>, std::greater<>> m_Queue;   // also those since forgotten
	};
}
