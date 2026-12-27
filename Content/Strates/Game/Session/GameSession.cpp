#include "GameSession.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <sstream>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Blocks/GameBlocks.h>
#include <Game/Items/GameItems.h>
#include <Game/Items/Mantle.h>

namespace Strates
{
	namespace
	{
		constexpr float kSaveEvery = 60.0f;     // seconds
		constexpr float kStreamBudget = 2.0f;   // milliseconds a frame for what the jobs bring back

		std::filesystem::path PathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

		std::uint32_t FreshSeed() { return std::uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000) | 1u; }
	}

	GameSession::GameSession(IVoxelRenderer& renderer, const GameOptions& options, const std::string& saveFolder, ISounds* sounds) : m_World(m_Blocks)
	{
		RegisterGameBlocks(m_Blocks);
		m_Blocks.Freeze(m_Tiles);
		m_Items.AddBlocks(m_Blocks);
		RegisterGameItems(m_Items);
		RegisterGameRecipes(m_Recipes);
		std::vector<CreatureKind> kinds = MakeBestiary(m_Tiles);
		renderer.Clear();
		renderer.SetTiles(m_Tiles);

		m_Storage = std::make_unique<FileWorldStorage>(PathOf(saveFolder) / PathOf(options.World), m_Blocks);
		const WorldStorage::Values values = m_Storage->LoadValues();
		const auto seed = values.find("graine");
		m_Seed = seed != values.end() ? std::uint32_t(std::stoul(seed->second)) : options.Seed ? options.Seed : FreshSeed();
		m_Generator = std::make_unique<TerraceGenerator>(m_Blocks, m_Seed);

		m_Sounds = sounds;
		m_Volley = std::make_unique<Volley>(m_Tiles);
		m_Weather = std::make_unique<Weather>(m_Tiles, m_Seed);
		m_Storm = options.Storm;
		m_Ticks = RandomTicks(FreshSeed());
		m_Player.Keeps = [this](const glm::ivec3& at)
		{
			const auto shelf = m_Shelves.find({ at.x, at.y, at.z });
			if (shelf == m_Shelves.end() || shelf->second.IsEmpty()) return false;
			Tell("Empty the shelves first");
			return true;
		};
		m_Creatures = std::make_unique<Population>(std::move(kinds), m_Seed ^ FreshSeed());
		const auto heard = [this](Sound sound, const glm::vec3& at) { if (m_Sounds) m_Sounds->Play(sound, at, sound <= Sound::StepEarth ? 0.35f : 0.8f, 0.92f + 0.16f * m_Dice.Unit()); };
		m_Player.Heard = m_Creatures->Heard = heard;
		m_World.OnRemoved = [heard](const glm::ivec3& at, const Block& block) { heard(BreakOf(block.GetMatter()), glm::vec3(at) + 0.5f); };
		m_Volley->OnHit = [heard](const glm::vec3& at, bool creature) { heard(creature ? Sound::Strike : Sound::Shatter, at); };
		m_Atlas.ColorAt = [this](int x, int z)
		{
			const int height = m_Generator->GroundHeight(x, z);
			if (height < kSeaLevel) return glm::vec3(0.22f, 0.44f, 0.56f) * (1.0f - 0.03f * float(std::min(kSeaLevel - height, 16)));
			// One bed out of two darker, and lighter with the height: cliffs show as lines.
			return glm::min(m_Generator->BiomeAt(x, z).PlantColor * (0.62f + 0.012f * float(height - kSeaLevel)) * (height / 6 % 2 ? 1.0f : 0.86f), glm::vec3(1.0f));
		};
		m_Creatures->CountryAt = [this](int x, int z) -> const std::string& { return m_Generator->BiomeAt(x, z).Name; };
		m_Dice = Random(FreshSeed());
		m_Creatures->OnFell = [this](const Drop& drop) { Give(drop); m_Callings.Learn(Calling::Keeper, 5.0f); };
		m_Callings.OnRise = [this](Calling calling, int rank) { Tell(std::string(Callings::Name(calling)) + ", rank " + std::to_string(rank)); if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.5f); };
		m_Parade = options.Parade;
		m_Camp = m_Generator->SpawnPoint();
		m_Player.GetBody().Position = m_Camp;
		if (values.empty())
		{
			// To start with: something to see in the dark and to build with.
			if (const Item* lamp = m_Items.Find("lampion")) m_Player.Bag().Add(*lamp, 12);
			if (const Item* planks = m_Items.Find("planches")) m_Player.Bag().Add(*planks, 40);
		}
		else Restore(values);

		m_World.OnBroken = [this](const BrokenBlock& broken, const Block& block)
		{
			const bool dug = block.GetMatter() == Matter::Rock || block.GetMatter() == Matter::Earth;
			for (Drop drop : block.Leaves(broken, m_Dice))
			{
				if (block.Grade() > 0 && m_Dice.Chance(m_Callings.SecondFind())) drop.Count *= 2;
				Give(drop);
			}
			if (dug) m_Callings.Learn(Calling::Delver, 0.4f + 1.6f * float(block.Grade()));
			if (block.Key() == "cache") { Tell("A sealed cache gives up what it kept"); m_Callings.Learn(Calling::Wanderer, 15.0f); }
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
		if (std::istringstream in(text("sante")); in)
		{
			float vigour, warmth;
			if (in >> vigour >> warmth) m_Player.Health().Restore(vigour, warmth);
		}
		if (std::istringstream in(text("camp")); in)
		{
			glm::vec3 at;
			if (in >> at.x >> at.y >> at.z) m_Camp = at;
		}
		m_Player.Bag().Load(text("sac"), m_Items);
		m_Callings.Load(text("voies"));
		LoadShelves(text("rangements"));
		m_Atlas.Load(text("carte"));
		if (const Item* worn = m_Items.Find(text("manteau"))) m_Player.Worn = { worn, 1, 0 };
	}

	void GameSession::Save()
	{
		std::ostringstream player, hour, health, camp;
		const glm::vec3 at = m_Player.GetBody().Position;
		player << at.x << ' ' << at.y << ' ' << at.z << ' ' << m_Player.Yaw << ' ' << m_Player.Pitch << ' ' << m_Player.Flying;
		hour << m_Day.Time << ' ' << m_Day.Day;
		health << m_Player.Health().Vigour() << ' ' << m_Player.Health().Warmth();
		camp << m_Camp.x << ' ' << m_Camp.y << ' ' << m_Camp.z;
		m_Storage->SaveValues({ { "sante", health.str() }, { "camp", camp.str() }, { "voies", m_Callings.Save() }, { "rangements", SaveShelves() }, { "carte", m_Atlas.Save() }, { "manteau", m_Player.Worn.Empty() ? std::string("-") : m_Player.Worn.What->Key() }, { "graine", std::to_string(m_Seed) }, { "joueur", player.str() }, { "heure", hour.str() }, { "sac", m_Player.Bag().Save() } });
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
		if (m_Parade)
		{
			m_Parade = false;
			const glm::vec3 ahead(-std::sin(m_Player.Yaw), 0.0f, -std::cos(m_Player.Yaw)), right(-ahead.z, 0.0f, ahead.x);
			float side = -2.4f;
			for (const char* key : { "feuilletin", "arpenteur", "lucine", "grisou" })
			{
				m_Creatures->Add(*m_Creatures->Find(key), m_Player.GetBody().Position + ahead * 5.0f + right * side + glm::vec3(0.0f, 0.6f, 0.0f)).Yaw = m_Player.Yaw + 0.4f;
				side += 1.6f;
			}
		}
		m_SinceFainted += dt;
		m_NoticeAge += dt;
		m_Player.DigSpeed = m_Callings.DigSpeed();
		m_Player.Pace = m_Callings.Pace();
		m_Player.Update(m_World, Fight(intent, dt), dt);
		if (const UseContext::Shot shot = m_Player.TakeThrown(); shot.Harm > 0.0f)
			m_Volley->Throw(m_Player.Eye() + m_Player.Forward() * 0.4f - glm::vec3(0.0f, 0.12f, 0.0f), m_Player.Forward() * shot.Speed + glm::vec3(0.0f, 1.0f, 0.0f), shot.Harm * m_Callings.Force(), shot.Color);
		m_Volley->Update(m_World, *m_Creatures, dt);
		m_Atlas.Update(m_Player.GetBody().Position);
		m_Creatures->Update(m_World, m_Player.GetBody().Position, m_Player.Flying ? nullptr : &m_Player.Health(), m_Day.Night(), dt);
		const glm::ivec3 here = BlockAt(m_Player.GetBody().Position);
		m_Weather->Update(float(m_Day.Day) + m_Day.Time, m_Generator->BiomeAt(here.x, here.z).Weather, m_Storm, dt);
		m_Ticks.Update(m_World, m_Player.GetBody().Position, m_Weather->GrowthRate(), dt);
		AnswerBell();
		Live(dt);
		Listen(dt);
		if ((m_SinceSave += dt) > kSaveEvery) Save();
		return true;
	}

	PlayerIntent GameSession::Fight(PlayerIntent intent, float dt)
	{
		m_StrikeWait = std::max(0.0f, m_StrikeWait - dt);
		if (!intent.Break) return intent;
		const BlockHit& wall = m_Player.Target();
		Creature* aimed = m_Creatures->Aimed(m_Player.Eye(), m_Player.Forward(), wall.Hit ? std::min(wall.Distance, 3.6f) : 3.6f);
		if (!aimed) return intent;
		intent.Break = false;   // not the block behind it
		if (m_StrikeWait > 0.0f) return intent;
		m_StrikeWait = 0.45f;
		const glm::vec3 aimedAt = aimed->GetBody().Position;
		Inventory& bag = m_Player.Bag();
		m_Creatures->Strike(*aimed, (bag.Held().Empty() ? 2.0f : bag.Held().What->Strength()) * m_Callings.Force(), m_Player.GetBody().Position);
		if (m_Sounds) m_Sounds->Play(Sound::Strike, aimedAt, 0.8f, 0.9f + 0.2f * m_Dice.Unit());
		bag.WearOut(bag.Selected());
		return intent;
	}

	void GameSession::Live(float dt)
	{
		if (m_Player.LastOpened() == Station::Hearth) m_Camp = m_Player.GetBody().Position;
		m_Callings.Visit(BlockAt(m_Player.GetBody().Position));
		const auto* mantle = dynamic_cast<const Mantle*>(m_Player.Worn.What);
		m_Player.Health().Insulation = mantle ? mantle->Insulation() : 0.0f;
		m_Player.Health().Warding = 1.0f - (1.0f - (mantle ? mantle->Warding() : 0.0f)) * (1.0f - m_Callings.Endurance());
		if (m_Player.Flying) return;   // flying is for building in peace
		const Body& body = m_Player.GetBody();
		const glm::ivec3 head = BlockAt(m_Player.Eye());
		const std::uint8_t light = m_World.GetLight(head);
		Surroundings around;
		around.Night = m_Day.Night();
		around.Heat = m_Generator->BiomeAt(head.x, head.z).Heat;
		around.Lamp = float(light & 15) / 15.0f;
		around.Sheltered = (light >> 4) < 12;
		around.Weather = m_Weather->WarmthRate();
		around.InWater = body.InFluid();
		around.HeadInWater = m_World.TraitsAt(head).Fluid;
		m_Player.Health().Update(around, dt);
		if (m_Player.Health().Fainted()) WakeAtCamp();
	}

	void GameSession::Give(const Drop& drop)
	{
		const Item* item = m_Items.Find(drop.Item);
		if (item && m_Player.Bag().Add(*item, drop.Count) > 0) Tell("The bag is full");
	}

	void GameSession::AnswerBell()
	{
		const CreatureKind* kind = nullptr;
		if (const std::string called = m_Player.TakeCalled(); !called.empty())
		{
			kind = m_Creatures->Find(called);
			const glm::vec3 ahead = m_Player.Forward();
			glm::vec3 at = m_Player.GetBody().Position + glm::normalize(glm::vec3(ahead.x, 0.001f, ahead.z)) * 9.0f;
			Body room;
			room.Width = kind ? kind->Width : 1.0f;
			room.Height = kind ? kind->Height : 1.0f;
			for (int up = 0; up < 24 && room.Overlaps(m_World, at); ++up) at.y += 1.0f;
			if (!kind || m_Creatures->Great() || room.Overlaps(m_World, at))
			{
				Give({ "cloche", 1 });   // not lost for nothing
				Tell(m_Creatures->Great() ? "It is already awake" : "There is no room for what sleeps below");
			}
			else m_Creatures->Add(*kind, at + glm::vec3(0.0f, 0.5f, 0.0f));
		}

		kind = nullptr;
		m_Creatures->Great(&kind);
		if (kind && m_Facing.empty()) Tell(kind->Name + " wakes");
		m_Facing = kind ? kind->Name : std::string();
	}

	// "x y z bag|x y z bag|..."; empty ones are not worth writing.
	std::string GameSession::SaveShelves() const
	{
		std::string text;
		for (const auto& [at, kept] : m_Shelves)
			if (!kept.IsEmpty()) text += std::to_string(at[0]) + " " + std::to_string(at[1]) + " " + std::to_string(at[2]) + " " + kept.Save() + "|";
		return text;
	}

	void GameSession::LoadShelves(const std::string& text)
	{
		std::istringstream shelves(text);
		for (std::string shelf; std::getline(shelves, shelf, '|');)
		{
			std::istringstream in(shelf);
			std::array<int, 3> at;
			if (std::string kept; in >> at[0] >> at[1] >> at[2] >> kept) m_Shelves[at].Load(kept, m_Items);
		}
	}

	void GameSession::Listen(float dt)
	{
		if (!m_Sounds) return;
		const float hurting = m_Player.Health().Hurting();
		if (hurting > m_Hurting + 0.01f) m_Sounds->PlayHere(Sound::Hurt, 0.7f, 0.95f + 0.1f * m_Dice.Unit());
		m_Hurting = hurting;

		// Under a roof, the outside is faint and dull.
		const glm::ivec3 head = BlockAt(m_Player.Eye());
		const float open = float(m_World.GetLight(head) >> 4) / float(kMaxLight);
		const bool under = m_World.TraitsAt(head).Fluid;
		const float fall = m_Weather->Strength(), height = glm::clamp((m_Player.Eye().y - float(kSeaLevel)) / 60.0f, 0.0f, 1.0f);
		const bool rain = m_Weather->Kind() == Fall::Rain;
		const float wind = (0.05f + 0.12f * height + (rain ? 0.05f : m_Weather->Kind() == Fall::Spores ? 0.0f : 0.22f) * fall) * (0.15f + 0.85f * open);
		m_Sounds->Around(under ? 0.02f : wind, rain && !under ? 0.30f * fall * (0.25f + 0.75f * open) : 0.0f, under ? 1.0f : 0.75f * (1.0f - open));

		// Now and then a few notes, never the same: a walk on five degrees, lower at night.
		if (m_NotesLeft == 0 && (m_NextPhrase -= dt) <= 0.0f) { m_NotesLeft = m_Dice.Range(5, 11); m_NextNote = 0.0f; m_NextPhrase = 35.0f + 50.0f * m_Dice.Unit(); }
		if (m_NotesLeft > 0 && (m_NextNote -= dt) <= 0.0f)
		{
			static const float degrees[] = { 0.0f, 2.0f, 3.0f, 7.0f, 10.0f };   // semitones
			m_Degree = std::clamp(m_Degree + m_Dice.Range(-2, 2), 0, 9);
			const float semitones = degrees[m_Degree % 5] + 12.0f * float(m_Degree / 5) - (m_Day.Night() > 0.5f ? 5.0f : 0.0f);
			m_Sounds->PlayHere(Sound::Note, 0.16f, std::exp2(semitones / 12.0f));
			m_NextNote = m_Dice.Chance(0.3f) ? 0.9f : 0.45f;
			--m_NotesLeft;
		}
	}

	void GameSession::WakeAtCamp()
	{
		// Half of what was in the bag is lost on the way; the belt stays.
		Inventory& bag = m_Player.Bag();
		for (int slot = Inventory::kBelt; slot < Inventory::kSlots; ++slot)
			for (int lost = bag.At(slot).Count / 2; lost > 0; --lost) bag.TakeOne(slot);
		if (const CreatureKind* great = nullptr; m_Creatures->Great(&great)) m_Creatures->Dismiss(*great);   // it goes back to sleep
		m_Player.GetBody().Position = m_Camp;
		m_Player.GetBody().Velocity = glm::vec3(0.0f);
		m_Player.Health().Wake();
		if (m_Day.Night() > 0.2f)   // the next morning
		{
			if (m_Day.Time > 0.5f) ++m_Day.Day;
			m_Day.Time = 0.30f;
		}
		m_SinceFainted = 0.0f;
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
		m_Creatures->Build(m_World, view.Eye, std::min(view.ViewDistance, 80.0f), view.Bodies);
		m_Volley->Build(view.Bodies);
		m_Weather->Apply(m_World, view);
		return view;
	}

	std::string GameSession::BiomeName() const
	{
		const glm::ivec3 at = BlockAt(m_Player.GetBody().Position);
		return m_Generator->BiomeAt(at.x, at.z).Name;
	}
}
