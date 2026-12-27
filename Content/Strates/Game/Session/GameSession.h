#pragma once

#include <array>
#include <map>
#include <memory>

#include <Game/Blocks/BlockRegistry.h>
#include <Game/Creatures/Population.h>
#include <Game/Items/Recipe.h>
#include <Game/Player/Player.h>
#include <Game/Creatures/Volley.h>
#include <Game/Progress/Atlas.h>
#include <Game/Progress/Callings.h>
#include <Game/World/RandomTicks.h>
#include <Game/World/WorldStreamer.h>

#include "DayCycle.h"
#include "GameServices.h"
#include "Weather.h"

namespace Strates
{
	// A game being played: the world, who is in it, and its save. The scripts drive it; it knows nothing
	// of the engine.
	class GameSession
	{
	public:
		GameSession(IVoxelRenderer& renderer, const GameOptions& options, const std::string& saveFolder, ISounds* sounds = nullptr);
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
		Population& Creatures() { return *m_Creatures; }
		float SinceFainted() const { return m_SinceFainted; }   // seconds
		const Weather& Sky() const { return *m_Weather; }
		const Atlas& Map() const { return m_Atlas; }
		const glm::vec3& Camp() const { return m_Camp; }
		// What is kept on the shelf that stands there.
		Inventory& ShelfAt(const glm::ivec3& at) { return m_Shelves[{ at.x, at.y, at.z }]; }
		const Callings& Learnt() const { return m_Callings; }
		// The last thing worth telling, and for how long it has been told.
		const std::string& Notice() const { return m_Notice; }
		float NoticeAge() const { return m_NoticeAge; }

	private:
		void Restore(const WorldStorage::Values& values);
		void Live(float dt);                 // warmth, breath, fainting
		PlayerIntent Fight(PlayerIntent intent, float dt);
		void WakeAtCamp();
		void Tell(std::string notice) { m_Notice = std::move(notice); m_NoticeAge = 0.0f; }
		void Give(const Drop& drop);
		void AnswerBell();
		void Listen(float dt);               // blows felt, wind, rain, music

		std::string SaveShelves() const;
		void LoadShelves(const std::string& text);

		TileSet m_Tiles;
		BlockRegistry m_Blocks;
		ItemRegistry m_Items;
		RecipeBook m_Recipes{ m_Items };
		std::uint32_t m_Seed = 0;
		std::unique_ptr<WorldStorage> m_Storage;
		std::unique_ptr<TerraceGenerator> m_Generator;
		std::unique_ptr<Population> m_Creatures;
		World m_World;
		Player m_Player;
		DayCycle m_Day;
		float m_Time = 0.0f, m_SinceSave = 0.0f;
		std::map<std::array<int, 3>, Inventory> m_Shelves;
		std::unique_ptr<Weather> m_Weather;
		RandomTicks m_Ticks{ 1 };
		bool m_Storm = false;
		std::unique_ptr<Volley> m_Volley;
		Atlas m_Atlas;
		ISounds* m_Sounds = nullptr;
		float m_Hurting = 0.0f, m_NextPhrase = 25.0f, m_NextNote = 0.0f;
		int m_NotesLeft = 0, m_Degree = 0;
		Callings m_Callings;
		Random m_Dice{ 1 };
		std::string m_Notice;
		float m_NoticeAge = 1e6f;
		std::string m_Facing;                // the great creature that was there last frame
		float m_StrikeWait = 0.0f, m_SinceFainted = 1e6f;
		glm::vec3 m_Camp{ 0.0f };            // where one wakes up: the last hearth opened
		bool m_Parade = false;
		bool m_Started = false;
		std::unique_ptr<WorldStreamer> m_Streamer;   // last: its jobs use all the rest
	};
}
