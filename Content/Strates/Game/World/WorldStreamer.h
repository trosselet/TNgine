#pragma once

#include <Game/Base/WorkerPool.h>
#include <Game/Generation/WorldGenerator.h>
#include <Game/Render/IVoxelRenderer.h>

#include "World.h"
#include "WorldStorage.h"

namespace Strates
{
	// Keeps the world loaded around the player: columns are made (or read back), lit, then meshed, each
	// step by jobs on other threads, nearest first. Columns left behind are saved if they changed.
	class WorldStreamer
	{
	public:
		WorldStreamer(World& world, const WorldGenerator& generator, WorldStorage& storage, IVoxelRenderer& renderer, int viewDistance, int threads);
		~WorldStreamer();

		// Every frame: takes the finished jobs, for `milliseconds` at most, and starts the next ones.
		void Update(const glm::vec3& center, float milliseconds);
		// Writes every changed column (in the background; Flush waits).
		void SaveAll();
		void Flush();

		int ViewDistance() const { return m_ViewDistance; }
		void SetViewDistance(int columns) { m_ViewDistance = columns; }
		bool IsReady(const glm::vec3& at) const;   // the place is there and lit: one can stand on it
		float Progress() const { return m_Progress; }   // 0..1 of the view is on screen
		std::size_t Waiting() const { return m_Workers.Waiting(); }

	private:
		class StreamJob;
		class GenerateJob;
		class LightJob;
		class MeshJob;
		class SaveJob;

		void Unload(ColumnPos center);
		void Schedule(ColumnPos center);
		void Save(ColumnPos at, Column& column);
		void LightArrived(ColumnPos at, std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> light);

		World& m_World;
		const WorldGenerator& m_Generator;
		WorldStorage& m_Storage;
		IVoxelRenderer& m_Renderer;
		int m_ViewDistance;
		std::size_t m_MostWaiting;
		float m_Progress = 0.0f;
		std::vector<ColumnPos> m_Offsets;   // around the player, nearest first
		std::unordered_map<ColumnPos, int, ColumnPosHash> m_Generating;
		std::unordered_map<ColumnPos, std::pair<ColumnData, int>, ColumnPosHash> m_Saving;   // not on the disk yet
		WorkerPool m_Workers;               // last: its threads stop before the rest goes
	};
}
