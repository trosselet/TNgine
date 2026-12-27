#include "GameSession.h"

#include <chrono>
#include <filesystem>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Blocks/GameBlocks.h>
#include <Game/Items/GameItems.h>

namespace Strates
{
	namespace
	{
		constexpr float kSaveEvery = 60.0f;     // seconds
		constexpr float kStreamBudget = 2.0f;   // milliseconds a frame for what the jobs bring back

		std::filesystem::path PathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

		std::uint32_t FreshSeed() { return std::uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000) | 1u; }
	}

	GameSession::GameSession(IVoxelRenderer& renderer, const GameOptions& options, const std::string& saveFolder) : m_World(m_Blocks)
	{
		RegisterGameBlocks(m_Blocks);
		m_Blocks.Freeze(m_Tiles);
		m_Items.AddBlocks(m_Blocks);
		RegisterGameItems(m_Items);
		RegisterGameRecipes(m_Recipes);
		renderer.Clear();
		renderer.SetTiles(m_Tiles);

		m_Storage = std::make_unique<FileWorldStorage>(PathOf(saveFolder) / PathOf(options.World), m_Blocks);
		const WorldStorage::Values values = m_Storage->LoadValues();
		const auto seed = values.find("graine");
		m_Seed = seed != values.end() ? std::uint32_t(std::stoul(seed->second)) : options.Seed ? options.Seed : FreshSeed();
		m_Generator = std::make_unique<TerraceGenerator>(m_Blocks, m_Seed);

		m_Player.GetBody().Position = m_Generator->SpawnPoint();
		if (values.empty())
		{
			// To start with: something to see in the dark and to build with.
			if (const Item* lamp = m_Items.Find("lampion")) m_Player.Bag().Add(*lamp, 12);
			if (const Item* planks = m_Items.Find("planches")) m_Player.Bag().Add(*planks, 40);
		}
		else Restore(values);

		m_World.OnBroken = [this](const glm::ivec3&, const Block& block)
		{
			const Drop drop = block.GetDrop();
			if (const Item* item = m_Items.Find(drop.Item)) m_Player.Bag().Add(*item, drop.Count);
		};
		m_Streamer = std::make_unique<WorldStreamer>(m_World, *m_Generator, *m_Storage, renderer, options.ViewDistance, options.Threads);
	}

	GameSession::~GameSession() { Save(); }

	void GameSession::Restore(const WorldStorage::Values& values)
	{
		auto text = [&](const char* key) { const auto it = values.find(key); return it != values.end() ? it->second : std::string(); };
		if (std::istringstream in(text("joueur")); in)
		{
			glm::vec3 at; float yaw, pitch; bool flying;
			if (in >> at.x >> at.y >> at.z >> yaw >> pitch >> flying)
			{
				m_Player.GetBody().Position = at;
				m_Player.Yaw = yaw; m_Player.Pitch = pitch; m_Player.Flying = flying;
			}
		}
		if (std::istringstream in(text("heure")); in)
		{
			float time; int day;
			if (in >> time >> day) { m_Day.Time = time; m_Day.Day = day; }
		}
		m_Player.Bag().Load(text("sac"), m_Items);
	}

	void GameSession::Save()
	{
		std::ostringstream player, hour;
		const glm::vec3 at = m_Player.GetBody().Position;
		player << at.x << ' ' << at.y << ' ' << at.z << ' ' << m_Player.Yaw << ' ' << m_Player.Pitch << ' ' << m_Player.Flying;
		hour << m_Day.Time << ' ' << m_Day.Day;
		m_Storage->SaveValues({ { "graine", std::to_string(m_Seed) }, { "joueur", player.str() }, { "heure", hour.str() }, { "sac", m_Player.Bag().Save() } });
		m_Streamer->SaveAll();
		m_SinceSave = 0.0f;
	}

	bool GameSession::Update(const PlayerIntent& intent, float dt)
	{
		// Before the start, loading may take the whole frame.
		m_Streamer->Update(m_Player.GetBody().Position, m_Started ? kStreamBudget : 12.0f);
		if (!m_Streamer->IsReady(m_Player.GetBody().Position)) return false;
		m_Started = true;

		m_Time += dt;
		m_Day.Advance(dt);
		m_Player.Update(m_World, intent, dt);
		if ((m_SinceSave += dt) > kSaveEvery) Save();
		return true;
	}

	FrameView GameSession::View(float fovY) const
	{
		FrameView view;
		view.Eye = m_Player.Eye();
		view.Rotation = glm::lookAt(glm::vec3(0.0f), m_Player.Forward(), glm::vec3(0.0f, 1.0f, 0.0f));
		view.FovY = fovY;
		view.ViewDistance = float(m_Streamer->ViewDistance() * kSectionSize);
		view.Time = m_Time;
		view.Underwater = m_World.TraitsAt(BlockAt(view.Eye)).Fluid;
		m_Day.Light(view);

		const BlockHit& target = m_Player.Target();
		view.HasTarget = target.Hit;
		view.TargetLow = glm::vec3(target.Block);
		view.TargetHigh = view.TargetLow + 1.0f;
		view.Breaking = m_Player.BreakProgress();
		return view;
	}

	std::string GameSession::BiomeName() const
	{
		const glm::ivec3 at = BlockAt(m_Player.GetBody().Position);
		return m_Generator->BiomeAt(at.x, at.z).Name;
	}
}
