#pragma once

#include <memory>

#include <Game/Blocks/BlockRegistry.h>
#include <Game/Items/Recipe.h>
#include <Game/Player/Player.h>
#include <Game/World/WorldStreamer.h>

#include "DayCycle.h"
#include "GameServices.h"

namespace Strates
{
	// A game being played: the world, who is in it, and its save. The scripts drive it; it knows nothing
	// of the engine.
	class GameSession
	{
	public:
		GameSession(IVoxelRenderer& renderer, const GameOptions& options, const std::string& saveFolder);
		~GameSession();   // saves

		// False while the ground under the player is still loading: nothing moves.
		bool Update(const PlayerIntent& intent, float dt);
		// The view of the player, for the renderer.
		FrameView View(float fovY) const;
		void Save();

		World& GetWorld() { return m_World; }
		Player& GetPlayer() { return m_Player; }
		const Player& GetPlayer() const { return m_Player; }
		DayCycle& Day() { return m_Day; }
		const BlockRegistry& Blocks() const { return m_Blocks; }
		const ItemRegistry& Items() const { return m_Items; }
		const RecipeBook& Recipes() const { return m_Recipes; }
		const TileSet& Tiles() const { return m_Tiles; }
		const WorldStreamer& Streamer() const { return *m_Streamer; }
		std::string BiomeName() const;

	private:
		void Restore(const WorldStorage::Values& values);

		TileSet m_Tiles;
		BlockRegistry m_Blocks;
		ItemRegistry m_Items;
		RecipeBook m_Recipes{ m_Items };
		std::uint32_t m_Seed = 0;
		std::unique_ptr<WorldStorage> m_Storage;
		std::unique_ptr<TerraceGenerator> m_Generator;
		World m_World;
		Player m_Player;
		DayCycle m_Day;
		float m_Time = 0.0f, m_SinceSave = 0.0f;
		bool m_Started = false;
		std::unique_ptr<WorldStreamer> m_Streamer;   // last: its jobs use all the rest
	};
}
