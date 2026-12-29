#include "WorldStreamer.h"

#include <algorithm>

#include <Game/Meshing/SectionMesher.h>

namespace Strates
{
	class WorldStreamer::StreamJob : public Job
	{
	public:
		StreamJob(WorldStreamer& owner, ColumnPos at) : m_Owner(owner), m_At(at) {}

	protected:
		WorldStreamer& m_Owner;
		ColumnPos m_At;
	};

	class WorldStreamer::GenerateJob final : public StreamJob
	{
	public:
		using StreamJob::StreamJob;
		void Run() override
		{
			m_Data = m_Owner.m_Generator.Generate(m_At);
			// Saved blocks take the place of the generated ones; the colours stay.
			if (auto saved = m_Owner.m_Storage.Load(m_At)) m_Data.Blocks = saved->Blocks;
		}
		void Commit() override
		{
			m_Owner.m_Generating.erase(m_At);
			Column& column = m_Owner.m_World.Add(m_At);
			if (column.Generated) return;
			// Left and come back to before its save was written: that one is newer than the file.
			if (const auto saving = m_Owner.m_Saving.find(m_At); saving != m_Owner.m_Saving.end()) m_Data.Blocks = saving->second.first.Blocks;
			column.Data = std::move(m_Data);
			column.Generated = true;
		}

	private:
		ColumnData m_Data;
	};

	class WorldStreamer::LightJob final : public StreamJob
	{
	public:
		LightJob(WorldStreamer& owner, ColumnPos at, ColumnNeighbourhood around) : StreamJob(owner, at), m_Around(std::move(around)) {}
		void Run() override
		{
			m_Light = BuildLight(m_Around, m_Owner.m_World.Blocks().TraitsTable());
			m_Around = {};
		}
		void Commit() override { m_Owner.LightArrived(m_At, std::move(m_Light)); }

	private:
		ColumnNeighbourhood m_Around;
		std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> m_Light;
	};

	class WorldStreamer::MeshJob final : public StreamJob
	{
	public:
		MeshJob(WorldStreamer& owner, ColumnPos at, int section, const ColumnNeighbourhood& around) : StreamJob(owner, at), m_Section(section), m_Around(around) {}
		void Run() override
		{
			m_Mesh = BuildSectionMesh(m_Around, m_Section, m_Owner.m_World.Blocks());
			m_Around = {};
		}
		void Commit() override
		{
			Column* column = m_Owner.m_World.Find(m_At);
			if (!column) return;   // left behind meanwhile
			column->MeshBusy[std::size_t(m_Section)] = false;
			m_Owner.m_Renderer.SetSection({ m_At.X, m_Section, m_At.Z }, m_Mesh);
		}

	private:
		int m_Section;
		ColumnNeighbourhood m_Around;
		SectionMesh m_Mesh;
	};

	class WorldStreamer::SaveJob final : public StreamJob
	{
	public:
		SaveJob(WorldStreamer& owner, ColumnPos at, ColumnData data) : StreamJob(owner, at), m_Data(std::move(data)) {}
		void Run() override
		{
			m_Owner.m_Storage.Save(m_At, m_Data);
			m_Data = {};
		}
		void Commit() override
		{
			const auto it = m_Owner.m_Saving.find(m_At);
			if (it != m_Owner.m_Saving.end() && --it->second.second == 0) m_Owner.m_Saving.erase(it);
		}

	private:
		ColumnData m_Data;
	};

	WorldStreamer::WorldStreamer(World& world, const WorldGenerator& generator, WorldStorage& storage, IVoxelRenderer& renderer, int viewDistance, int threads)
		: m_World(world), m_Generator(generator), m_Storage(storage), m_Renderer(renderer), m_ViewDistance(viewDistance), m_MostWaiting(std::size_t(threads) * 4), m_Workers(threads)
	{
		// Meshes need lit neighbours, light needs neighbours: two more rings of columns than what is seen.
		const int reach = viewDistance + 2;
		for (int z = -reach; z <= reach; ++z)
			for (int x = -reach; x <= reach; ++x) m_Offsets.push_back({ x, z });
		std::sort(m_Offsets.begin(), m_Offsets.end(), [](ColumnPos a, ColumnPos b) { return a.X * a.X + a.Z * a.Z < b.X * b.X + b.Z * b.Z; });
	}

	WorldStreamer::~WorldStreamer()
	{
		SaveAll();
		Flush();
	}

	void WorldStreamer::Update(const glm::vec3& center, float milliseconds)
	{
		m_Workers.CommitFinished(milliseconds);
		const ColumnPos column = ColumnPos::Of(BlockAt(center));
		Unload(column);
		Schedule(column);
	}

	void WorldStreamer::Unload(ColumnPos center)
	{
		const int reach = m_ViewDistance + 4;   // further than what is loaded: no back and forth at the edge
		auto& columns = m_World.Columns();
		for (auto it = columns.begin(); it != columns.end();)
		{
			const ColumnPos at = it->first;
			if (std::max(std::abs(at.X - center.X), std::abs(at.Z - center.Z)) <= reach) { ++it; continue; }
			if (it->second.Modified) Save(at, it->second);
			for (int s = 0; s < kSectionsHigh; ++s) m_Renderer.SetSection({ at.X, s, at.Z }, {});
			it = columns.erase(it);
		}
	}

	void WorldStreamer::Schedule(ColumnPos center)
	{
		std::size_t room = m_Workers.Waiting();
		room = room < m_MostWaiting ? m_MostWaiting - room : 0;
		int shown = 0, wanted = 0;

		auto push = [&](std::unique_ptr<Job> job, float priority) { job->Priority = priority; m_Workers.Push(std::move(job)); if (room) --room; };
		ColumnNeighbourhood around;
		for (const ColumnPos& offset : m_Offsets)
		{
			const ColumnPos at{ center.X + offset.X, center.Z + offset.Z };
			const int ring = std::max(std::abs(offset.X), std::abs(offset.Z));
			const float distance = float(offset.X * offset.X + offset.Z * offset.Z);
			Column* column = m_World.Find(at);
			if (ring <= m_ViewDistance) ++wanted;
			if (!column || !column->Generated)
			{
				if (room && m_Generating.emplace(at, 1).second) push(std::make_unique<GenerateJob>(*this, at), distance);
				continue;
			}
			if (!room && !column->Urgent) continue;

			const float priority = column->Urgent ? distance - 1e6f : distance;
			if (ring <= m_ViewDistance + 1 && column->LightDirty && !column->LightBusy && m_World.Neighbourhood(at, &Column::Generated, around))
			{
				column->LightDirty = false;
				column->LightBusy = true;
				push(std::make_unique<LightJob>(*this, at, around), priority + 0.5f);
			}
			if (ring > m_ViewDistance || !column->Lit) continue;

			bool gathered = false, waiting = false;
			for (std::size_t s = 0; s < kSectionsHigh; ++s)
			{
				if (!column->MeshDirty[s]) continue;
				if (column->Data.Blocks[s] == EmptySection()) { column->MeshDirty[s] = false; continue; }   // the open sky
				waiting = true;
				if (column->MeshBusy[s]) continue;
				if (!gathered && !m_World.Neighbourhood(at, &Column::Lit, around)) break;
				gathered = true;
				column->MeshDirty[s] = false;
				column->MeshBusy[s] = true;
				push(std::make_unique<MeshJob>(*this, at, int(s), around), priority);
				waiting = false;
			}
			if (!waiting)
			{
				++shown;
				if (!column->LightDirty && !column->LightBusy) column->Urgent = false;
			}
		}
		m_Progress = room ? 1.0f : float(shown) / float(std::max(wanted, 1));
	}

	void WorldStreamer::LightArrived(ColumnPos at, std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> light)
	{
		Column* column = m_World.Find(at);
		if (!column) return;
		column->LightBusy = false;
		if (column->Lit)
		{
			// Only the sections that see a difference are meshed again.
			for (int s = 0; s < kSectionsHigh; ++s)
			{
				const SectionLight& before = *column->Data.Light[std::size_t(s)];
				const SectionLight& after = *light[std::size_t(s)];
				if (&before == &after || before == after) continue;
				glm::ivec3 low(kSectionSize), high(-1);
				for (int i = 0; i < kSectionVolume; ++i)
				{
					if (before[std::size_t(i)] == after[std::size_t(i)]) continue;
					const glm::ivec3 cell(i & kSectionMask, i >> (2 * kSectionBits), (i >> kSectionBits) & kSectionMask);
					low = glm::min(low, cell);
					high = glm::max(high, cell);
				}
				const glm::ivec3 origin(at.X * kSectionSize, s * kSectionSize, at.Z * kSectionSize);
				for (int corner = 0; corner < 8; ++corner) m_World.TouchMesh(origin + glm::ivec3(corner & 1 ? high.x : low.x, corner & 2 ? high.y : low.y, corner & 4 ? high.z : low.z));
			}
		}
		column->Data.Light = std::move(light);
		column->Lit = true;
	}

	void WorldStreamer::Save(ColumnPos at, Column& column)
	{
		column.Modified = false;
		auto& saving = m_Saving[at];
		saving.first = column.Data;
		++saving.second;
		auto job = std::make_unique<SaveJob>(*this, at, column.Data);
		job->Priority = -1e7f;
		m_Workers.Push(std::move(job));
	}

	void WorldStreamer::SaveAll()
	{
		for (auto& [at, column] : m_World.Columns())
			if (column.Modified) Save(at, column);
	}

	void WorldStreamer::Flush() { m_Workers.Drain(); }

	bool WorldStreamer::IsReady(const glm::vec3& at) const
	{
		const Column* column = m_World.Find(ColumnPos::Of(BlockAt(at)));
		return column && column->Lit;
	}
}
