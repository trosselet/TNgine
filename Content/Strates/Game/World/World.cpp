#include "World.h"

#include <algorithm>
#include <atomic>

#include <Game/Blocks/BlockKinds.h>
#include <Game/Render/SectionMesh.h>

namespace Strates
{
	namespace
	{
		std::size_t SectionOf(const glm::ivec3& at) { return std::size_t(at.y >> kSectionBits); }
		std::size_t CellOf(const glm::ivec3& at) { return std::size_t(CellIndex(at.x & kSectionMask, at.y & kSectionMask, at.z & kSectionMask)); }
		bool InHeight(const glm::ivec3& at) { return at.y >= 0 && at.y < kWorldHeight; }

		// A section to write in: its own when no job looks at it, else a copy.
		template<typename T>
		T& Writable(std::shared_ptr<const T>& shared)
		{
			// Only the main thread hands these pointers out, so a count of one cannot grow meanwhile.
			if (shared.use_count() != 1) shared = std::make_shared<T>(*shared);
			std::atomic_thread_fence(std::memory_order_acquire);
			return const_cast<T&>(*shared);
		}
	}

	const Column* World::Find(ColumnPos at) const
	{
		const auto it = m_Columns.find(at);
		return it != m_Columns.end() ? &it->second : nullptr;
	}
	Column* World::Find(ColumnPos at) { return const_cast<Column*>(static_cast<const World*>(this)->Find(at)); }

	bool World::IsLoaded(const glm::ivec3& at) const
	{
		const Column* column = Find(ColumnPos::Of(at));
		return column && column->Generated;
	}

	BlockId World::GetBlock(const glm::ivec3& at) const
	{
		const Column* column = InHeight(at) ? Find(ColumnPos::Of(at)) : nullptr;
		return column && column->Generated ? column->Data.Blocks[SectionOf(at)]->Ids[CellOf(at)] : kAir;
	}

	std::uint8_t World::GetMeta(const glm::ivec3& at) const
	{
		const Column* column = InHeight(at) ? Find(ColumnPos::Of(at)) : nullptr;
		return column && column->Generated ? column->Data.Blocks[SectionOf(at)]->Meta[CellOf(at)] : std::uint8_t(0);
	}

	std::uint8_t World::GetLight(const glm::ivec3& at) const
	{
		const Column* column = InHeight(at) ? Find(ColumnPos::Of(at)) : nullptr;
		return column && column->Generated ? (*column->Data.Light[SectionOf(at)])[CellOf(at)] : std::uint8_t(kMaxLight << 4);
	}

	float World::TopOf(const glm::ivec3& at) const
	{
		const BlockTraits& there = TraitsAt(at);
		if (!there.Solid) return 0.0f;
		if (there.Layered) return LayerBlock::Height(GetMeta(at));
		if (!there.Shaped) return 1.0f;
		float top = 0.0f;
		for (const CellBox& box : BoxesAt(at)) top = std::max(top, box.High.y);
		return top;
	}

	glm::vec3 World::PlantsAt(int x, int z) const
	{
		const Column* column = Find(ColumnPos::Of(x, z));
		if (!column || !column->Generated || !column->Data.Tint) return glm::vec3(1.0f);
		return UnpackColor((*column->Data.Tint)[std::size_t((x & (kSectionSize - 1)) + (z & (kSectionSize - 1)) * kSectionSize)]);
	}

	float World::RoofOver(int x, int z) const
	{
		const Column* column = Find(ColumnPos::Of(x, z));
		if (!column || !column->Generated) return float(kWorldHeight);
		for (int section = kSectionsHigh - 1; section >= 0; --section)
		{
			const auto& cells = column->Data.Blocks[std::size_t(section)];
			if (cells == EmptySection()) continue;
			for (int y = kSectionSize - 1; y >= 0; --y)
			{
				const BlockTraits& there = m_Blocks.Traits(cells->Ids[std::size_t(CellIndex(x & kSectionMask, y, z & kSectionMask))]);
				if (!there.Solid && !there.Fluid) continue;
				const glm::ivec3 at(x, section * kSectionSize + y, z);
				return float(at.y) + (there.Layered || there.Shaped ? TopOf(at) : 1.0f);
			}
		}
		return 0.0f;
	}

	BoxList World::BoxesAt(const glm::ivec3& at) const
	{
		BoxList out;
		const Block& block = BlockAt(at);
		if (block.Traits().Layered) out.Add(glm::vec3(0.0f), { 1.0f, LayerBlock::Height(GetMeta(at)), 1.0f });
		else block.Boxes(GetMeta(at), out);
		return out;
	}

	bool World::SetBlock(const glm::ivec3& at, BlockId block, std::uint8_t meta)
	{
		Column* column = InHeight(at) ? Find(ColumnPos::Of(at)) : nullptr;
		if (!column || !column->Generated) return false;

		const BlockTraits& former = m_Blocks.Traits(GetBlock(at));
		SectionBlocks& cells = Writable(column->Data.Blocks[SectionOf(at)]);
		cells.Ids[CellOf(at)] = block;
		cells.Meta[CellOf(at)] = meta;
		column->Modified = true;

		// The exact light comes from a job in a moment; until then, a close guess from around the cell.
		const BlockTraits& traits = m_Blocks.Traits(block);
		if (traits.LightLoss != former.LightLoss || traits.LightEmitted != former.LightEmitted) Relight(at, *column, traits);
		TouchMesh(at);
		m_Blocks.Get(block).OnSet(*this, at);

		for (int face = 0; face < kFaces; ++face)
		{
			const glm::ivec3 next = at + FaceNormal(face);
			BlockAt(next).OnNeighbourChanged(*this, next);
		}
		if (OnPut) OnPut(at, m_Blocks.Get(block));
		return true;
	}

	void World::Relight(const glm::ivec3& at, Column& column, const BlockTraits& traits)
	{
		int sky = 0, glow = traits.LightEmitted;
		for (int face = 0; face < kFaces; ++face)
		{
			const int light = GetLight(at + FaceNormal(face));
			const bool shaft = face == int(Face::Up) && (light >> 4) == kMaxLight && traits.LightLoss == 0;
			sky = std::max(sky, shaft ? kMaxLight : (light >> 4) - std::max<int>(1, traits.LightLoss));
			glow = std::max(glow, (light & 15) - std::max<int>(1, traits.LightLoss));
		}
		Writable(column.Data.Light[SectionOf(at)])[CellOf(at)] = std::uint8_t((std::max(sky, 0) << 4) | std::max(glow, 0));

		// Every column its light may reach.
		for (int dz = -kMaxLight; dz <= kMaxLight; dz += kMaxLight)
			for (int dx = -kMaxLight; dx <= kMaxLight; dx += kMaxLight)
				if (Column* near = Find(ColumnPos::Of(at.x + dx, at.z + dz))) near->LightDirty = near->Urgent = true;
	}

	void World::Wake(const glm::ivec3& at, float seconds)
	{
		const double when = m_Now + double(seconds);
		const auto [it, added] = m_Waking.emplace(KeyOf(at), when);
		if (!added && it->second <= when) return;
		it->second = when;
		m_Queue.push({ when, at });
	}

	void World::Advance(float dt)
	{
		m_Now += double(std::min(dt, 0.1f));
		for (int left = 160; left > 0 && !m_Queue.empty() && m_Queue.top().When <= m_Now;)   // the others the next frame
		{
			const Alarm alarm = m_Queue.top();
			m_Queue.pop();
			const auto it = m_Waking.find(KeyOf(alarm.At));
			if (it == m_Waking.end() || it->second != alarm.When) continue;   // forgotten, or sooner since
			m_Waking.erase(it);
			--left;
			if (!IsLoaded(alarm.At)) Wake(alarm.At, 2.0f);   // when one comes back
			else BlockAt(alarm.At).OnWake(*this, alarm.At);
		}
	}

	void World::Break(const glm::ivec3& at, bool wasted)
	{
		const Block& block = BlockAt(at);
		const std::uint8_t meta = GetMeta(at);
		if (block.Id() == kAir || !SetBlock(at, block.Traits().Wet ? Blocks().Find("eau") : kAir)) return;
		if (OnRemoved) OnRemoved(at, block);
		if (OnBroken && !wasted) OnBroken({ *this, at, meta }, block);
	}

	bool World::Neighbourhood(ColumnPos at, bool Column::* ready, ColumnNeighbourhood& out) const
	{
		for (int dz = -1; dz <= 1; ++dz)
			for (int dx = -1; dx <= 1; ++dx)
			{
				const Column* column = Find({ at.X + dx, at.Z + dz });
				if (!column || !(column->*ready)) return false;
				out[std::size_t((dz + 1) * 3 + dx + 1)] = column->Data;
			}
		return true;
	}

	void World::TouchMesh(const glm::ivec3& at)
	{
		// A cell shades the faces around it: sections within one cell.
		for (int dz = -1; dz <= 1; dz += 2)
			for (int dx = -1; dx <= 1; dx += 2)
			{
				Column* column = Find(ColumnPos::Of(at.x + dx, at.z + dz));
				if (!column) continue;
				for (int dy = -1; dy <= 1; dy += 2)
				{
					const int y = at.y + dy;
					if (y >= 0 && y < kWorldHeight) column->MeshDirty[std::size_t(y >> kSectionBits)] = true;
				}
				column->Urgent = true;
			}
	}
}
