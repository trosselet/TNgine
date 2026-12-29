#include "GameSession.h"

#include "Barrels.h"
#include "Stands.h"
#include "Rigging.h"

#include <Game/World/Felling.h>

#include <optional>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <sstream>
#include <utility>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Blocks/BlockKinds.h>
#include <Game/Blocks/GameBlocks.h>
#include <Game/Blocks/NetworkBlocks.h>
#include <Game/Blocks/RailBlock.h>
#include <Game/Blocks/WetBlocks.h>
#include <Game/Items/BuildingWand.h>
#include <Game/Items/GameItems.h>
#include <Game/Items/Tempering.h>
#include <Game/Items/RightTool.h>
#include <Game/Items/Rune.h>
#include <Game/Items/Implements.h>
#include <Game/Items/Mantle.h>
#include <Game/Items/Company.h>

namespace Strates
{
	namespace
	{
		constexpr float kSaveEvery = 60.0f;     // seconds
		constexpr float kStreamBudget = 2.0f;   // milliseconds a frame for what the jobs bring back

		std::filesystem::path PathOf(const std::string& utf8) { return std::filesystem::path(std::u8string(utf8.begin(), utf8.end())); }

		std::uint32_t FreshSeed() { return std::uint32_t(std::chrono::system_clock::now().time_since_epoch().count() / 1000) | 1u; }
	}

	GameSession::GameSession(IVoxelRenderer& renderer, const GameOptions& options, const std::string& saveFolder, ISounds* sounds)
		: m_Renderer(renderer), m_ViewDistance(options.ViewDistance > 0 ? options.ViewDistance : Settings{}.ViewDistance), m_Threads(options.Threads), m_World(m_Blocks)
	{
		RegisterGameBlocks(m_Blocks);
		m_Blocks.Freeze(m_Tiles);
		m_Items.AddBlocks(m_Blocks);
		RegisterGameItems(m_Items);
		RegisterGameRecipes(m_Recipes);
		std::vector<CreatureKind> kinds = MakeBestiary(m_Tiles);
		m_Guide = std::make_unique<const Guide>(m_Blocks, m_Items, m_Recipes, kinds);
		m_HandView = HandView(m_Tiles);
		m_Models = ItemModels(m_Tiles);
		m_Figure = Figure(m_Tiles);
		renderer.Clear();
		renderer.SetTiles(m_Tiles);

		const std::filesystem::path folder = PathOf(saveFolder) / PathOf(options.World);
		m_Realms[1].Suffix = "pli";
		m_Realms[2].Suffix = "four";
		for (Realm& realm : m_Realms) realm.Storage = std::make_unique<FileWorldStorage>(realm.Suffix.empty() ? folder : folder / realm.Suffix, m_Blocks);   // the first also keeps the state of the game
		const WorldStorage::Values values = m_Realms[0].Storage->LoadValues();
		const auto seed = values.find("graine");
		m_Seed = seed != values.end() ? std::uint32_t(std::stoul(seed->second)) : options.Seed ? options.Seed : FreshSeed();
		// Worlds made before editions were counted are of the first one.
		if (const auto edition = values.find("terres"); edition != values.end()) m_Edition = std::atoi(edition->second.c_str());
		else if (!values.empty()) m_Edition = 1;
		m_Realms[0].Land = std::make_unique<TerraceGenerator>(m_Blocks, m_Seed, m_Edition);
		m_Realms[1].Land = std::make_unique<FoldGenerator>(m_Blocks, m_Seed);
		m_Realms[2].Land = std::make_unique<KilnGenerator>(m_Blocks, m_Seed);

		m_Sounds = sounds;
		m_Errands = Errands(m_Seed);
		m_Errands.IsHamlet = [this](glm::ivec2 square) { return HamletIn(square).has_value(); };
		m_Volley = std::make_unique<Volley>(m_Tiles);
		m_LineTile = m_Tiles.Index("lueur");
		m_PlankTile = m_Tiles.Index("planches");
		m_VehicleTiles = { m_Tiles.Index("planches"), m_Tiles.Index("machine"), m_LineTile };
		m_Angling = Angling(FreshSeed());
		m_Weather = std::make_unique<Weather>(m_Tiles, m_Seed);
		m_Storm = options.Storm;
		m_Omens = Omens(m_Seed, static_cast<Omen>(options.Omen));
		m_Ticks = RandomTicks(FreshSeed());
		m_Snow = SnowCover(FreshSeed());
		m_Player.Keeps = [this](const glm::ivec3& at)
		{
			const auto shelf = Here().Shelves.find({ at.x, at.y, at.z });
			if (shelf == Here().Shelves.end() || shelf->second.IsEmpty()) return false;
			Tell(m_World.BlockAt(at).GetStation() == Station::Stand ? "Take what is on it first" : "Empty it, or carry it: Ctrl and right click, empty hand");
			return true;
		};
		m_Creatures = std::make_unique<Population>(std::move(kinds), m_Seed ^ FreshSeed());
		const auto heard = [this](Sound sound, const glm::vec3& at) { if (m_Sounds) m_Sounds->Play(sound, at, sound <= Sound::StepEarth ? 0.35f : 0.8f, 0.92f + 0.16f * m_Dice.Unit()); };
		m_Player.Heard = m_Creatures->Heard = m_Angling.Heard = heard;
		m_World.Occupied = [this](const glm::ivec3& at)
		{
			bool there = false;
			const auto look = [&](const Body& body) { there |= glm::all(glm::lessThan(body.Low(), glm::vec3(at + 1))) && glm::all(glm::greaterThan(body.High(), glm::vec3(at))); };
			look(m_Player.GetBody());
			m_Creatures->Each(look);
			return there;
		};
		m_World.OnPut = [this](const glm::ivec3& at, const Block& block) { if (m_Snowing) return; if (dynamic_cast<const CropBlock*>(&block) && m_World.GetMeta(at) == 0) m_Journal.Note(Deed::Sow, block.Key()); if (block.GetStation() == Station::Trough) Here().Kept.Notice(at); if (block.GetStation() == Station::Home) Here().Homes.Notice(at); if (dynamic_cast<const ScarecrowBlock*>(&block) && !(m_World.GetMeta(at) & ScarecrowBlock::kOther)) Here().Watch.Notice(at); else Here().Watch.Forget(at); Here().Goods.Notice(at, block); m_Networks.clear(); };
		for (Realm& realm : m_Realms)
		{
			const auto inside = [this, &realm](Station station, const glm::ivec3& at) { return m_World.BlockAt(at).GetStation() == station ? &KeptAt(realm, at) : nullptr; };
			realm.Kept.TroughAt = [inside](const glm::ivec3& at) { return inside(Station::Trough, at); };
			realm.Kept.ChestAt = [inside](const glm::ivec3& at) { return inside(Station::Shelf, at); };
			realm.Homes.ChestAt = realm.Kept.ChestAt;
			realm.Homes.Tells = [this](const std::string& what) { Tell(what); };
			realm.Homes.OnMovedIn = [this] { m_Journal.Note(Deed::Host, ""); if (m_Sounds) m_Sounds->PlayHere(Sound::Bell, 0.4f, 1.3f); };
			realm.Kept.OnBorn = [this](const std::string& key) { m_Journal.Note(Deed::Breed, key); if (const CreatureKind* kind = m_Creatures->Find(key)) Tell("A young " + kind->Name + " is born"); m_Callings.Learn(Calling::Keeper, 6.0f); };
			realm.Goods.ChestAt = [inside](const glm::ivec3& at) { for (const Station keeps : { Station::Shelf, Station::Barrel, Station::Trough }) if (Inventory* chest = inside(keeps, at)) return chest; return static_cast<Inventory*>(nullptr); };
			realm.Goods.Known = [this](const std::string& key) { return m_Items.Find(key); };
			realm.Goods.Book = &m_Recipes;
			realm.Goods.CatchAt = [this](const glm::ivec3& at, Random& dice) { return std::string(Angling::Catch(WatersAt(at), dice)); };
			realm.Goods.IsStore = [this](const glm::ivec3& at) { return dynamic_cast<const StorageCore*>(&m_World.BlockAt(at)) != nullptr; };
			realm.Goods.Store = [this](const glm::ivec3& at, const ItemStack& stack) { return NetworkAt(at).Put(stack); };
			realm.Goods.OnFreed = [this](const ItemStack& stack) { if (!m_Player.Bag().Put(stack)) Tell("The bag is full"); };
		}
		m_World.OnRemoved = [this, heard](const glm::ivec3& at, const Block& block) { if (dynamic_cast<const RailBlock*>(&block)) RailBlock::Join(m_World, at); if (block.GetStation() == Station::Note) Here().Notes.erase({ at.x, at.y, at.z }); if (block.GetStation() == Station::Way) Here().Ways.erase({ at.x, at.y, at.z }); if (block.GetStation() == Station::Zipline) m_RopesBack += Here().Ropes.Remove(at); heard(BreakOf(block.GetMatter()), glm::vec3(at) + 0.5f); };
		m_Volley->OnHit = [this, heard](const glm::vec3& at, bool creature)
		{
			heard(creature ? Sound::Strike : Sound::Shatter, at);
			m_Debris.Burst(m_World, at, glm::vec3(0.0f, 1.0f, 0.0f), 2.0f, 5, { m_LineTile, creature ? glm::vec3(1.0f, 0.62f, 0.50f) : glm::vec3(0.80f, 0.76f, 0.84f), creature ? 0.5f : 0.0f, 0.035f });
			if (creature) { m_SinceHit = 0.0f; m_HitFell = false; }
		};
		m_Creatures->Guarded = [this](const glm::ivec3& at) { return Here().Watch.Guards(at); };
		m_Creatures->Shoots = [this](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { m_Volley->Throw(from, velocity, shot, true); };
		m_Volley->OnWound = [this](const Shot& shot, float share, const glm::vec3& from)
		{
			m_Player.Health().Blow(from, shot.Harm * share);
			if (shot.Chill > 0.0f) m_Player.Health().Chill(shot.Chill * 2.0f);
		};
		m_Volley->OnStopped = [this](const glm::ivec3& at, const Shot& shot)
		{
			if (!dynamic_cast<const DummyBlock*>(&m_World.BlockAt(at))) return;
			Drill(at, shot.Harm);
			if (const BlockHit& seen = m_Player.Target(); !seen.Hit || seen.Block != at) Tell(m_Practice.Told(at));   // too far to read it there
		};
		m_Volley->OnBurst = [this](const glm::vec3& at, const Shot& shot) { Blast(at, shot); };
		m_Realms[0].Map.ColorAt = [land = m_Realms[0].Land.get()](int x, int z)
		{
			const int height = land->GroundHeight(x, z);
			if (height < kSeaLevel) return glm::vec3(0.22f, 0.44f, 0.56f) * (1.0f - 0.03f * float(std::min(kSeaLevel - height, 16)));
			// One bed out of two darker, and lighter with the height: cliffs show as lines.
			if (height > TerraceGenerator::kSnowLine) return glm::vec3(height / 6 % 2 ? 0.97f : 0.88f);
			return glm::min(land->BiomeAt(x, z).PlantColor * (0.62f + 0.012f * float(height - kSeaLevel)) * (height / 6 % 2 ? 1.0f : 0.86f), glm::vec3(1.0f));
		};
		m_Realms[1].Map.ColorAt = [land = m_Realms[1].Land.get()](int x, int z)
		{
			const int height = land->GroundHeight(x, z);
			return height < 0 ? glm::vec3(0.13f, 0.10f, 0.20f) : land->BiomeAt(x, z).PlantColor * (0.45f + 0.005f * float(height));
		};
		m_Realms[2].Map.ColorAt = [land = m_Realms[2].Land.get()](int x, int z)
		{
			const int height = land->GroundHeight(x, z);
			return height < 0 ? glm::vec3(0.16f, 0.10f, 0.13f) : height < KilnGenerator::kGlass ? glm::vec3(1.0f, 0.56f, 0.20f) : land->BiomeAt(x, z).PlantColor * (0.42f + 0.010f * float(height - KilnGenerator::kGlass)) * (height / 4 % 2 ? 1.0f : 0.88f);
		};
		m_Creatures->CountryAt = [this](int x, int z) -> const std::string& { return Here().Land->BiomeAt(x, z).Name; };
		m_Dice = Random(FreshSeed());
		m_Creatures->OnFell = [this](const Drop& drop) { Give(drop); m_Callings.Learn(Calling::Keeper, 5.0f); };
		m_Creatures->Sign = m_LineTile;
		m_Creatures->OnRank = [this](const Creature& who, const CreatureKind& kind)
		{
			Tell("Your " + kind.Name + " reaches rank " + std::to_string(who.Tie.Rank()));
			if (who.Tie.Rank() <= 3) m_Journal.Reach(Deed::Raise, who.Tie.Rank());
		};
		m_Creatures->OnDown = [this](const CreatureKind& kind) { m_Errands.Fell(kind.Key); m_Journal.Note(Deed::Fell, kind.Key); m_Beaten += kind.Hostile && m_Omen == Omen::Restless; if (m_Player.Helped.Spoils > 0.0f) m_Player.Health().Feed(0.0f, m_Player.Helped.Spoils); };
		m_Callings.OnRise = [this](Calling calling, int rank) { Tell(std::string(Callings::Name(calling)) + ", rank " + std::to_string(rank) + (m_Talents.Waiting(m_Callings) > 0 ? ": a talent to choose  [K]" : "")); if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.5f); };
		m_Parade = options.Parade;
		m_Siege.Tells = [this](const std::string& text) { Tell(text); };
		m_Siege.Heard = heard;
		m_Siege.OnHeld = [this]
		{
			Give({ "plaque_aurine", 2 });
			Give({ "sel_trempe", 2 });
			Give({ "feuillet", 8 });
			Tell("The hamlet is safe  +2 Gold Plate  +2 Upgrade Salt  +8 Soft Flake");
			m_Journal.Note(Deed::Fell, "raid");
			m_Callings.Learn(Calling::Keeper, 40.0f);
			if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.6f);
		};
		if (options.Elites) m_Creatures->Rare = 1.0f;
		m_Creatures->OnElite = [this](const EliteTrait& trait, const CreatureKind& kind)
		{
			Tell("You brought down a " + trait.Name + ' ' + kind.Name);
			m_Journal.Note(Deed::Fell, "elite");
			m_Callings.Learn(Calling::Keeper, 20.0f);
			if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.5f);
		};
		m_Camp = m_Realms[0].Land->SpawnPoint();
		m_Player.GetBody().Position = m_Camp;
		if (values.empty())
		{
			// To start with: something to see in the dark and to build with.
			if (const Item* lamp = m_Items.Find("lampion")) m_Player.Bag().Add(*lamp, 12);
			if (const Item* planks = m_Items.Find("planches")) m_Player.Bag().Add(*planks, 40);
		}
		else Restore(values);

		m_Delve = std::make_unique<Delve>(m_Blocks, m_Items);
		m_Delve->Tells = [this](const std::string& what) { Tell(what); };
		m_Delve->Heard = [this](Sound sound, const glm::vec3& at) { if (m_Sounds) m_Sounds->Play(sound, at, 0.8f, 1.0f); };
		m_World.OnBroken = [this](const BrokenBlock& broken, const Block& block)
		{
			m_Debris.Burst(m_World, glm::vec3(broken.At) + 0.5f, glm::vec3(0.0f, 0.8f, 0.0f), 2.6f, 12, ChipsOf(block, broken.Meta, broken.At, 0.06f));
			const bool dug = block.GetMatter() == Matter::Rock || block.GetMatter() == Matter::Earth;
			for (Drop drop : block.Leaves(broken, m_Dice))
			{
				if (block.Grade() > 0 && m_Dice.Chance(m_Callings.SecondFind() + m_Player.Helped.Finds + (m_Digging && !m_Player.Bag().Held().Empty() ? m_Player.Bag().Held().Runes().Finds : 0.0f))) drop.Count *= 2;
				Give(drop);
			}
			if (m_Digging && !m_One && m_Player.Helped.Veins && block.Grade() > 0 && block.GetMatter() == Matter::Rock && !block.Usable() && block.GetStation() == Station::Hand)
			{
				if (m_VeinOf != block.Id()) { m_Vein.clear(); m_VeinOf = block.Id(); }
				if (m_Vein.empty()) m_VeinLeft = 16;
				m_Vein.push_back(broken.At);
			}
			if (m_Digging && !m_One) Cut(broken.At, block);
			if (dug) m_Callings.Learn(Calling::Delver, 0.4f + 1.6f * float(block.Grade()));
			if (block.Key() == "reliquaire_ouvert") m_Errands.Opened();
			if (block.Key() == "tresor" || (block.Key() == "reliquaire_ouvert" && m_Dice.Chance(0.5f))) Give({ GameRunes()[std::size_t(m_Dice.Range(0, int(GameRunes().size()) - 1))], 1 });
			m_Journal.Note(Deed::Open, block.Key());
			if (block.Key() == "tresor") { Tell("The treasure of the dungeon is yours"); m_Callings.Learn(Calling::Wanderer, 30.0f); }
			if (block.Key() == "cache" || block.Key() == "reliquaire_ouvert") { Tell(block.Key() == "cache" ? "The sealed chest is open" : "The guarded chest is open"); m_Callings.Learn(Calling::Wanderer, 15.0f); }
		};
		m_Creatures->Realm = m_Here;
		StartStreaming();
	}

	void GameSession::StartStreaming()
	{
		m_Streamer = std::make_unique<WorldStreamer>(m_World, *Here().Land, *Here().Storage, m_Renderer, m_ViewDistance, m_Threads);
	}

	void GameSession::Travel(int realm, const glm::vec3& to, bool gate)
	{
		Dismount();
		// This world is written and put away.
		m_Streamer.reset();
		for (const auto& [at, column] : m_World.Columns())
			for (int section = 0; section < kSectionsHigh; ++section) m_Renderer.SetSection({ at.X, section, at.Z }, {});
		m_World.Columns().clear();
		m_World.ForgetAll();
		m_Around.Forget();
		m_Networks.clear();
		m_Creatures->DismissKeepers();
		m_Siege.End(*m_Creatures);
		m_Delve->Rest();
		m_Warded.reset();
		Here().Kept.Rest(*m_Creatures);
		m_Creatures->Clear();
		m_Volley->Clear();
		m_Vein.clear();
		m_Cut.clear();
		m_Debris.Clear();
		m_Angling.Cut();
		m_Player.LetGo();

		m_Gate = m_Blocks.Find(realm == 2 || m_Here == 2 ? "four" : "pli");
		m_Here = m_Creatures->Realm = realm;
		m_Player.GetBody().Position = to;
		m_Player.GetBody().Velocity = glm::vec3(0.0f);
		m_Firm = to;
		if (gate)
		{
			// The nearest firm and dry ground.
			const glm::ivec3 from = BlockAt(to);
			const int lowest = realm == 0 ? kSeaLevel + 2 : realm == 2 ? KilnGenerator::kGlass + 2 : 1;
			const auto firm = [&](int x, int z) { return Here().Land->GroundHeight(x, z) >= lowest && Here().Land->GroundHeight(x + 2, z) >= lowest; };
			bool found = false;
			for (int radius = 0; radius <= 512 && !found; radius += 4)
				for (int side = 0; side < 16 && !found; ++side)
				{
					const float angle = float(side) * 0.3927f;
					const int x = from.x + int(std::sin(angle) * float(radius)), z = from.z + int(std::cos(angle) * float(radius));
					if (!(found = firm(x, z))) continue;
					m_Player.GetBody().Position = glm::vec3(float(x) + 0.5f, float(Here().Land->GroundHeight(x, z) + 1), float(z) + 0.5f);
				}
		}
		m_Started = false;
		m_Arriving = true;
		m_ByGate = gate;
		StartStreaming();
	}

	void GameSession::FindWay(const glm::ivec3& stone)
	{
		auto& ways = Here().Ways;
		if (ways.contains({ stone.x, stone.y, stone.z })) return;
		const auto hamlet = NearestHamlet();
		const std::string first = hamlet && glm::length(glm::vec2(hamlet->x - stone.x, hamlet->z - stone.z)) < float(Hamlet::kWide) ? "Hamlet" : Here().Land->BiomeAt(stone.x, stone.z).Name;
		const auto taken = [&](const std::string& name) { return std::any_of(ways.begin(), ways.end(), [&](const auto& way) { return way.second == name; }); };
		std::string name = first;
		for (int i = 2; taken(name); ++i) name = first + ' ' + std::to_string(i);
		NameWay(stone, name);
		Tell("You know this Travel Stone from now on");
		m_Journal.Note(Deed::Reach, "borne");
	}

	void GameSession::LookOut(const glm::ivec3& lens)
	{
		// The higher the lens, the further one sees.
		const int squares = std::clamp((lens.y - kSeaLevel) / 3, 0, 40);
		if ((m_World.GetLight(lens) >> 4) < 14) { Tell("There is a roof over it: nothing to see from here"); return; }
		if (squares <= Atlas::kSight) { Tell("Nothing to see from so low: take it up a mountain"); return; }
		Here().Map.Reveal(glm::vec3(lens), squares);
		if (m_Sounds) m_Sounds->PlayHere(Sound::Bell, 0.35f, 1.5f);
		Tell("You see the land " + std::to_string(squares * Atlas::kSquare) + " blocks around: it is on your map now (M)");
	}

	bool GameSession::TakeWay(const glm::ivec3& stone)
	{
		if (!Here().Ways.contains({ stone.x, stone.y, stone.z })) return false;
		if (m_Creatures->Great()) { Tell("Not with that thing awake"); return false; }
		if (m_Siege.On()) { Tell("Not during a raid"); return false; }
		if (!m_Player.Flying && !m_Player.Health().Spend(kWayWarmth)) { Tell("Too cold for that: warm up first"); return false; }
		m_Leaving = stone;
		return true;
	}

	bool GameSession::Arrive()
	{
		Body& body = m_Player.GetBody();
		const glm::ivec3 here = BlockAt(body.Position);
		constexpr int kAround = 8;
		for (int corner = 0; corner < 4; ++corner)
			if (!m_World.IsLoaded({ here.x + (corner & 1 ? kAround : -kAround), 1, here.z + (corner & 2 ? kAround : -kAround) })) return false;
		m_Arriving = false;
		if (m_ByGate)
		{
			const BlockId gate = m_Gate;
			std::optional<glm::ivec3> stone;
			for (int y = -24; y <= 24 && !stone; ++y)
				for (int z = -kAround; z <= kAround && !stone; ++z)
					for (int x = -kAround; x <= kAround && !stone; ++x)
						if (m_World.GetBlock(here + glm::ivec3(x, y, z)) == gate) stone = here + glm::ivec3(x, y, z);
			if (stone)
			{
				for (const int face : { 0, 1, 4, 5 })   // beside it, where one can stand
				{
					const glm::ivec3 foot = *stone + FaceNormal(face);
					const glm::vec3 stand = glm::vec3(foot) + glm::vec3(0.5f, 0.0f, 0.5f);
					if (body.Overlaps(m_World, stand) || !m_World.TraitsAt(foot - glm::ivec3(0, 1, 0)).Solid) continue;
					body.Position = stand;
					break;
				}
			}
			else
			{
				const glm::ivec3 at = here + glm::ivec3(2, 0, 0);
				if (!m_World.TraitsAt(at - glm::ivec3(0, 1, 0)).Solid) m_World.SetBlock(at - glm::ivec3(0, 1, 0), m_Blocks.Find("appareil"));
				m_World.SetBlock(at, gate);
			}
		}
		for (int up = 0; up < kWorldHeight && body.Overlaps(m_World, body.Position); ++up) body.Position.y += 1.0f;
		Tell(Here().Land->BiomeAt(here.x, here.z).Name);
		return true;
	}

	GameSession::~GameSession() { Save(); }

	void GameSession::SetViewDistance(int columns)
	{
		m_ViewDistance = columns;
		if (m_Streamer) m_Streamer->SetViewDistance(columns);
	}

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
		std::istringstream friends(text("compagnons"));
		for (std::string one; friends >> one;)   // its kind alone, in older saves
		{
			std::replace(one.begin(), one.end(), '/', ' ');
			std::istringstream in(one);
			std::string key;
			in >> key;
			const CreatureKind* kind = m_Creatures->Find(key);
			if (!kind || m_Creatures->Friends() >= Population::kMostFriends) continue;
			Creature& who = m_Creatures->Add(*kind, glm::vec3(0.0f));
			who.Befriend();
			Bond tie;
			int does = 0;
			if (in >> does >> tie.Deeds >> tie.Collar >> tie.Realm >> tie.Post.x >> tie.Post.y >> tie.Post.z)
			{
				tie.Does = Bond::Order(std::clamp(does, 0, 2));
				tie.Collar = std::clamp(tie.Collar, 0, 3);
				who.Tie = tie;
				who.GetBody().Position = tie.Post;
			}
		}
		const auto world = [this](int realm) { return realm > 0 && realm < int(m_Realms.size()) ? realm : 0; };
		m_Here = world(std::atoi(text("monde").c_str()));
		if (std::istringstream in(text("camp")); in)
		{
			glm::vec3 at;
			if (in >> at.x >> at.y >> at.z) m_Camp = at;
			if (int realm; in >> realm) m_CampRealm = world(realm);
		}
		m_Player.Bag().Load(text("sac"), m_Items);
		m_Callings.Load(text("voies"));
		m_Talents.Load(text("talents"));
		for (Realm& realm : m_Realms)
		{
			const auto of = [&](const char* key) { return text(realm.Suffix.empty() ? key : (std::string(key) + '_' + realm.Suffix).c_str()); };
			LoadShelves(realm, of("rangements"));
			LoadNotes(realm.Notes, of("panneaux"));
			LoadNotes(realm.Ways, of("bornes"));
			realm.Kept.Load(of("elevage"));
			realm.Homes.Load(of("logis"));
			realm.Goods.Load(of("machines"), m_Items);
			realm.Map.Load(of("carte"));
			realm.Marks.Load(of("reperes"));
			realm.Vehicles.Load(of("vehicules"));
			realm.Ropes.Load(of("cordes"));
			realm.Watch.Load(of("epouvantails"));
			realm.Lost.Load(of("sacs_perdus"), m_Items);
		}
		{
			std::istringstream in(text("terminal"));
			if (glm::ivec3 at; in >> m_TerminalRealm >> at.x >> at.y >> at.z) m_Terminal = at;
		}
		if (const Item* worn = m_Items.Find(text("manteau"))) m_Player.Worn = { worn, 1, 0 };
		if (const Item* wing = m_Items.Find(text("aile")); dynamic_cast<const Wing*>(wing)) m_Player.Sail = { wing, 1, 0 };
		if (const Item* pack = m_Items.Find(text("dos")); dynamic_cast<const Backpack*>(pack)) m_Player.Pack = { pack, 1, 0 };
		m_Player.Drunk.Load(text("breuvages"), m_Items);
		m_Player.Suit = Armour::Load(text("armure"), m_Items);
		m_Errands.Load(text("services"));
		m_Journal.Load(text("journal"));
		m_Tips.Load(text("conseils"));
		m_Kept.Load(text("rappels"), m_Recipes);
		m_Burden.Load(text("porte"), m_Items);
		std::istringstream trinkets(text("parures"));
		std::size_t place = 0;
		for (std::string key; place < m_Player.Trinkets.size() && trinkets >> key;)
			if (const Item* one = m_Items.Find(key); dynamic_cast<const Wing*>(one)) m_Player.Sail = { one, 1, 0 };   // worn among them, once
			else if (const auto* trinket = dynamic_cast<const Trinket*>(one)) m_Player.Trinkets[place++] = { trinket, 1, 0 };
	}

	void GameSession::Save()
	{
		std::ostringstream player, hour, health, camp, friends, trinkets;
		for (const ItemStack& worn : m_Player.Trinkets) if (!worn.Empty()) trinkets << worn.What->Key() << ' ';
		m_Creatures->EachFriend([&](const Creature& who, const CreatureKind& kind)
		{
			const Bond& tie = who.Tie;
			friends << kind.Key << '/' << int(tie.Does) << '/' << tie.Deeds << '/' << tie.Collar << '/' << tie.Realm << '/' << tie.Post.x << '/' << tie.Post.y << '/' << tie.Post.z << ' ';
		});
		const glm::vec3 at = m_Player.Carried && Here().Ropes.Riding() ? Here().Ropes.Start() : m_Player.GetBody().Position;   // never left hanging in the air
		player << at.x << ' ' << at.y << ' ' << at.z << ' ' << m_Player.Yaw << ' ' << m_Player.Pitch << ' ' << m_Player.Flying;
		hour << m_Day.Time << ' ' << m_Day.Day;
		health << m_Player.Health().Vigour() << ' ' << m_Player.Health().Warmth();
		camp << m_Camp.x << ' ' << m_Camp.y << ' ' << m_Camp.z << ' ' << m_CampRealm;
		WorldStorage::Values values{ { "terres", std::to_string(m_Edition) }, { "terminal", m_Terminal ? std::to_string(m_TerminalRealm) + " " + std::to_string(m_Terminal->x) + " " + std::to_string(m_Terminal->y) + " " + std::to_string(m_Terminal->z) : std::string("-") }, { "services", m_Errands.Save() }, { "journal", m_Journal.Save() }, { "conseils", m_Tips.Save() }, { "rappels", m_Kept.Save(m_Recipes) }, { "porte", m_Burden.Save() }, { "breuvages", m_Player.Drunk.Save() }, { "parures", trinkets.str() }, { "armure", Armour::Save(m_Player.Suit) }, { "compagnons", friends.str() }, { "sante", health.str() }, { "camp", camp.str() }, { "voies", m_Callings.Save() }, { "talents", m_Talents.Save() }, { "monde", std::to_string(m_Here) },
			 { "manteau", m_Player.Worn.Empty() ? std::string("-") : m_Player.Worn.What->Key() }, { "aile", m_Player.Sail.Empty() ? std::string("-") : m_Player.Sail.What->Key() }, { "dos", m_Player.Pack.Empty() ? std::string("-") : m_Player.Pack.What->Key() }, { "graine", std::to_string(m_Seed) }, { "joueur", player.str() }, { "heure", hour.str() }, { "sac", m_Player.Bag().Save() } };
		for (Realm& realm : m_Realms)
		{
			const auto keep = [&](const char* key, std::string value) { values[realm.Suffix.empty() ? std::string(key) : std::string(key) + '_' + realm.Suffix] = std::move(value); };
			keep("rangements", SaveShelves(realm));
			keep("panneaux", SaveNotes(realm.Notes));
			keep("bornes", SaveNotes(realm.Ways));
			keep("epouvantails", realm.Watch.Save());
			keep("elevage", realm.Kept.Save(*m_Creatures));
			keep("logis", realm.Homes.Save());
			keep("machines", realm.Goods.Save());
			keep("carte", realm.Map.Save());
			keep("reperes", realm.Marks.Save());
			keep("vehicules", realm.Vehicles.Save());
			keep("cordes", realm.Ropes.Save());
			keep("sacs_perdus", realm.Lost.Save());
		}
		m_Realms[0].Storage->SaveValues(values);
		m_Streamer->SaveAll();
		m_SinceSave = 0.0f;
	}

	bool GameSession::Update(const PlayerIntent& asked, float dt)
	{
		const PlayerIntent intent = Bear(asked);
		if (m_Leaving)
		{
			const glm::ivec3 stone = *std::exchange(m_Leaving, std::nullopt);
			Travel(m_Here, glm::vec3(stone) + glm::vec3(0.5f, 1.0f, 0.5f), false);   // on top of it
		}
		// Before the start, loading may take the whole frame.
		m_Streamer->Update(m_Player.GetBody().Position, m_Started ? kStreamBudget : 12.0f);
		if (!m_Streamer->IsReady(m_Player.GetBody().Position)) return false;
		if (m_Arriving && !Arrive()) return false;
		if (!m_Started) m_Creatures->Gather(m_World, m_Player.GetBody().Position, true);
		m_Started = true;

		m_Time += dt;
		m_Day.Advance(dt);
		if (m_Parade)
		{
			m_Parade = false;
			const glm::vec3 ahead(-std::sin(m_Player.Yaw), 0.0f, -std::cos(m_Player.Yaw)), right(-ahead.z, 0.0f, ahead.x);
			// Those who live there by day.
			const glm::ivec3 here = BlockAt(m_Player.GetBody().Position);
			const Place place{ Here().Land->BiomeAt(here.x, here.z).Name, Night() > 0.9f ? 1.0f : 0.0f, 0.0f, 1.0f, Tonight() == Omen::Restless, m_Player.GetBody().Position.y };
			float side = -3.2f;
			std::size_t trait = 0;
			for (const CreatureKind& kind : m_Creatures->Kinds())
			{
				if (kind.Realm != m_Here || !kind.Likes(place) || kind.Swims != m_World.TraitsAt(BlockAt(m_Player.Eye())).Fluid) continue;
				Creature& who = m_Creatures->Add(kind, m_Player.GetBody().Position + ahead * 5.0f + right * side + glm::vec3(0.0f, 0.6f, 0.0f));
				who.Yaw = m_Player.Yaw + 0.4f;
				if (kind.Hostile && m_Creatures->Rare >= 1.0f && who.Greatness() < 0.0f) who.Crown(EliteTraits()[trait++ % EliteTraits().size()]);
				side += 2.0f;
			}
		}
		m_SinceFainted += dt;
		m_NoticeAge += dt;
		m_Practice.Update(dt);
		m_Player.Drunk.Update(dt);
		m_Player.Helped = Trinket::Sum(m_Player.Trinkets);
		m_Player.Helped += Armour::Sum(m_Player.Suit);
		m_Player.Helped += m_Talents.Sum();
		const Boons& helped = m_Player.Helped += m_Player.Drunk.Sum();
		m_Player.DigSpeed = m_Callings.DigSpeed() * (1.0f + helped.Dig);
		m_Player.Pace = m_Callings.Pace() * (1.0f + helped.Pace) * (m_Burden.Any() ? Burden::kPace : 1.0f);
		const PlayerIntent left = Collect(Meet(Fight(Drive(intent, dt), dt)));
		if (intent.Pick) PickAimed();
		if (intent.Suit) TakeRightTool();
		const ItemStack held = m_Player.Bag().Held();
		const int hand = m_Player.Bag().Selected();
		m_One = intent.Dive;
		m_Digging = true;
		m_Player.Update(m_World, left, dt);
		m_Digging = false;
		FollowVein();
		BringDown();
		Roll(intent, dt);
		Slide(intent, dt);
		Accompany(dt);
		if (m_Player.LastOpened() == Station::Network) { m_Terminal = m_Player.OpenedAt(); m_TerminalRealm = m_Here; }
		if (m_Player.LastOpened() == Station::Way) FindWay(m_Player.OpenedAt());
		if (m_Player.LastOpened() == Station::Lookout) { m_Player.TakeOpened(); LookOut(m_Player.OpenedAt()); }
		if (m_Player.LastOpened() == Station::Zipline) { m_Player.TakeOpened(); TieOrRide(m_Player.OpenedAt()); }
		if (m_Player.LastOpened() == Station::Rest) { m_Player.TakeOpened(); Sleep(); }
		if (m_Player.TakeSleep()) Bivouac();
		if (m_Player.LastOpened() == Station::Home) { m_Player.TakeOpened(); Tell(Here().Homes.Say(m_World, m_Player.OpenedAt())); }
		if (m_Player.LastOpened() == Station::Fold)
		{
			m_Player.TakeOpened();
			if (m_Sounds) m_Sounds->PlayHere(Sound::Bell, 0.5f, 1.6f);
			Travel(m_Here == 1 ? 0 : 1, m_Player.GetBody().Position, true);
			return false;
		}
		if (m_Player.LastOpened() == Station::Kiln)
		{
			m_Player.TakeOpened();
			if (m_Sounds) m_Sounds->PlayHere(Sound::Bell, 0.5f, 0.6f);
			Travel(m_Here == 2 ? 0 : 2, m_Player.GetBody().Position, true);
			return false;
		}
		if (m_Here == 1 && m_Player.GetBody().Position.y < -6.0f)   // off the edge: back to the ground, softly
		{
			const glm::ivec3 under = BlockAt(m_Player.GetBody().Position);
			const int ground = std::max(m_Realms[0].Land->GroundHeight(under.x, under.z), kSeaLevel);
			Travel(0, { m_Player.GetBody().Position.x, float(ground + 2), m_Player.GetBody().Position.z }, false);
			return false;
		}
		Shoot();
		Watch(dt);
		Defend(dt);
		m_Volley->Quarry = m_Player.Flying ? nullptr : &m_Player.GetBody();
		m_Volley->Update(m_World, *m_Creatures, dt);
		if (m_Player.TakeWhistle())
		{
			Tell(m_Creatures->Friends() > 0 ? "Your friends come back to you" : "Nobody answers");
			m_Creatures->EachFriend([](Creature& who, const CreatureKind&) { who.Tie.Does = Bond::Order::Follow; });
			m_Creatures->Gather(m_World, m_Player.GetBody().Position, true);
		}
		if (const UseContext::Ring wave = m_Player.TakeWave(); wave.Harm > 0.0f)
		{
			m_Creatures->StrikeAround(m_Player.GetBody().Position, wave.Wide, wave.Harm * Might(0.0f));
			if (m_Sounds) m_Sounds->PlayHere(Sound::Bell, 0.8f, 0.6f);
		}
		// The last one of a stack was used, or a tool broke: the next one comes from the bag.
		if (Inventory& bag = m_Player.Bag(); !held.Empty() && bag.Held().Empty() && bag.Selected() == hand && (held.What->MaxStack() > 1 || held.Lifetime() > 0))
		{
			const bool more = bag.Refill(*held.What);
			if (held.Lifetime() > 0) Tell(held.What->Name() + (more ? " broke: you take the next one" : " broke"));
		}
		m_Sinks = intent.Dive;
		Haul(dt);
		Fish(dt);
		Settle(dt);
		Aim(dt);
		Advise(dt);
		Here().Map.Update(m_Player.GetBody().Position);
		if ((m_SinceAround += dt) < 1.0f) m_Around.Update(m_World, m_Player.GetBody().Position, m_Here == 2);
		m_Creatures->Update(m_World, m_Player.GetBody().Position, m_Player.Flying ? nullptr : &m_Player.Health(), Night(), dt);
		const glm::ivec3 here = BlockAt(m_Player.GetBody().Position);
		m_Weather->Update(float(m_Day.Day) + m_Day.Time, Falling(here.x, here.z, here.y), m_Storm, dt);
		m_Snowing = true;   // nothing else has to know
		m_Snow.Update(m_World, m_Player.GetBody().Position, m_Weather->Kind() == Fall::Rime ? m_Weather->Strength() : 0.0f, [this](int x, int z)
		{
			for (const glm::ivec2 near : { glm::ivec2(0, 0), glm::ivec2(12, 0), glm::ivec2(-12, 0), glm::ivec2(0, 12), glm::ivec2(0, -12) })   // it drifts over the edge of the country
				if (Falling(x + near.x, z + near.y, Here().Land->GroundHeight(x + near.x, z + near.y)) == Fall::Rime) return true;
			return false;
		}, dt);
		m_Snowing = false;
		m_Ticks.Update(m_World, m_Player.GetBody().Position, m_Weather->GrowthRate(), dt);
		Feel(intent, dt);
		if (const std::string told = m_Player.TakeTold(); !told.empty()) Tell(told);
		if (const std::string given = m_Player.TakeGiven(); !given.empty()) Give({ given, 1 });
		const auto touch = [this](const Body& body) { const glm::ivec3 foot = BlockAt(body.Position + glm::vec3(0.0f, 0.03f, 0.0f)); m_World.BlockAt(foot).OnTouched(m_World, foot); };
		if (!m_Player.Flying) touch(m_Player.GetBody());
		m_Creatures->Each(touch);
		m_World.Advance(dt);
		m_Delve->Update(m_World, *m_Creatures, m_Player, dt);
		Ward(intent);
		AnswerBell();
		Live(dt);
		Listen(dt);
		if ((m_SinceSave += dt) > kSaveEvery) Save();
		return true;
	}

	Fall GameSession::Falling(int x, int z, int y) const
	{
		return m_Here == 0 && y > TerraceGenerator::kSnowLine ? Fall::Rime : Here().Land->BiomeAt(x, z).Weather;
	}

	float GameSession::Might(float share) const
	{
		const Boons& helped = m_Player.Helped;
		return m_Callings.Force() * (1.0f + helped.Force + share) * (m_Player.Health().Vigour() < 35.0f ? 1.0f + helped.Fury : 1.0f);
	}

	void GameSession::TakeRightTool()
	{
		const BlockHit& target = m_Player.Target();
		Inventory& bag = m_Player.Bag();
		constexpr float kFar = 12.0f;   // a creature is seen coming
		const float wall = target.Hit ? std::min(target.Distance, kFar) : kFar;
		if (m_Creatures->Aimed(m_Player.Eye(), m_Player.Forward(), wall, nullptr, true))
		{
			if (const int slot = RightTool::ForFoe(bag); slot >= 0) bag.Grasp(slot);
			else Tell("No weapon in your bag");
			return;
		}
		if (!target.Hit) return;
		const Block& block = m_World.BlockAt(target.Block);
		if (const int slot = RightTool::For(bag, block); slot >= 0) bag.Grasp(slot);
		else Tell(block.Hardness() < 0.0f ? "Nothing breaks this" : block.Grade() > 0 ? "No tool in your bag is strong enough for " + block.Name() : "No tool in your bag is better than the hand for " + block.Name());
	}

	void GameSession::PickAimed()
	{
		const BlockHit& target = m_Player.Target();
		if (!target.Hit) return;
		const Block& block = m_World.BlockAt(target.Block);
		// The block itself, or else what it leaves: Dirt for Moss.
		for (const std::string& key : { block.Key(), block.GetDrop().Item })
			if (const Item* item = m_Items.Find(key); item && m_Player.Bag().Bring(*item)) return;
		Tell("No " + block.Name() + " in your bag");
	}

	void GameSession::Shoot()
	{
		if (Shot shot = m_Player.TakeThrown(); shot.Harm > 0.0f)
		{
			shot.Harm *= Might(m_Player.Helped.Aim);
			shot.Pierce += m_Player.Helped.Pierce;
			m_Volley->Throw(m_Player.Eye() + m_Player.Forward() * 0.4f - glm::vec3(0.0f, 0.12f, 0.0f), m_Player.Forward() * shot.Speed + glm::vec3(0.0f, shot.Weight * 0.09f, 0.0f), shot);
		}
		for (const std::string& key : m_Volley->Collect(m_Player.GetBody().Position + glm::vec3(0.0f, 0.9f, 0.0f), 1.9f)) Give({ key, 1 });
	}

	void GameSession::Blast(const glm::vec3& at, const Shot& shot)
	{
		if (m_Sounds) m_Sounds->Play(Sound::Slam, at, 0.9f, 1.2f + 0.2f * m_Dice.Unit());
		if (!shot.Plants.empty())
		{
			glm::ivec3 there = BlockAt(at);
			for (int i = 0; i < 4 && !m_World.TraitsAt(there - glm::ivec3(0, 1, 0)).Solid; ++i) --there.y;
			const BlockTraits& now = m_World.TraitsAt(there);
			if (m_World.IsLoaded(there) && !now.Solid && !now.Fluid && (now.Replaceable || m_World.GetBlock(there) == kAir)) m_World.SetBlock(there, m_Blocks.Find(shot.Plants));
		}
		if (shot.Digs < 0) return;
		// Whoever stands too close feels it.
		if (const float far = glm::length(m_Player.GetBody().Position + glm::vec3(0.0f, 0.9f, 0.0f) - at); far < shot.Burst && !m_Player.Flying) m_Player.Health().Blow(at, 22.0f * (1.0f - far / shot.Burst));
		const float wide = shot.Burst * 0.75f;
		const glm::ivec3 low = BlockAt(at - wide), high = BlockAt(at + wide);
		for (int y = high.y; y >= low.y; --y)
			for (int z = low.z; z <= high.z; ++z)
				for (int x = low.x; x <= high.x; ++x)
				{
					const glm::ivec3 there(x, y, z);
					if (glm::length(glm::vec3(there) + 0.5f - at) > wide) continue;
					const Block& block = m_World.BlockAt(there);
					// Only the ground itself: neither what was built to be used, nor what is kept.
					if ((block.GetMatter() != Matter::Rock && block.GetMatter() != Matter::Earth) || block.Hardness() < 0.0f || block.Grade() > shot.Digs) continue;
					if (!m_World.TraitsAt(there).FullCube || block.Usable() || block.GetStation() != Station::Hand) continue;
					m_World.Break(there);
				}
	}

	Debris::Look GameSession::ChipsOf(const Block& block, std::uint8_t meta, const glm::ivec3& at, float size) const
	{
		const BlockTraits& traits = block.Traits();
		Debris::Look look = Debris::Of(m_Tiles, traits.FullCube ? block.FaceTile(0, meta) : traits.Tiles[0], m_LineTile, size);
		if (traits.Tinted) look.Color *= m_World.PlantsAt(at.x, at.z);
		return look;
	}

	void GameSession::Struck(const Creature& who)
	{
		const Body& body = who.GetBody();
		const glm::vec3 eye = m_Player.Eye(), middle = body.Position + glm::vec3(0.0f, body.Height * 0.55f, 0.0f), way = glm::normalize(middle - eye);
		const glm::vec3 at = middle - way * body.Width * 0.5f;
		m_Debris.Burst(m_World, at, -way * 1.5f + glm::vec3(0.0f, 1.0f, 0.0f), 2.2f, 8, { m_LineTile, glm::vec3(1.0f, 0.62f, 0.50f), 0.5f, 0.04f });
		m_Player.Shake({ 0.012f, -0.012f });
		m_SinceHit = 0.0f;
	}

	void GameSession::Parry(const Vitals::Catch& caught)
	{
		const glm::vec3 me = m_Player.GetBody().Position, at = m_Player.Eye() + m_Player.Forward() * 0.7f - glm::vec3(0.0f, 0.2f, 0.0f);
		if (const int slot = m_Player.ShieldSlot(); slot >= 0)
		{
			if (const float back = caught.Harm * m_Player.Bag().At(slot).Runes().Thorns; back > 0.0f)
				if (Creature* who = m_Creatures->Striker(caught.From)) m_Creatures->Strike(*who, back, me);
			if (m_Player.Bag().WearOut(slot)) Tell("Your shield is broken");
		}
		if (caught.Parried) m_Creatures->Daze(caught.From, me, 1.6f);
		m_Player.Shake({ 0.0f, caught.Parried ? 0.02f : -0.03f });
		if (m_Sounds) m_Sounds->PlayHere(caught.Parried ? Sound::Bell : Sound::BreakFibre, caught.Parried ? 0.45f : 0.6f, caught.Parried ? 2.2f : 1.3f);
		m_Debris.Burst(m_World, at, m_Player.Forward() * 1.5f + glm::vec3(0.0f, 1.0f, 0.0f), 1.6f, caught.Parried ? 10 : 4, { m_LineTile, caught.Parried ? glm::vec3(1.0f, 0.86f, 0.46f) : glm::vec3(0.80f, 0.64f, 0.52f) });
	}

	void GameSession::Feel(const PlayerIntent& intent, float dt)
	{
		if (const Vitals::Push push = m_Player.Health().TakePush(); push.Harm > 0.0f) m_Player.Shove(push.From, push.Harm);
		if (const Vitals::Catch caught = m_Player.Health().TakeCaught(); caught.Harm > 0.0f) Parry(caught);
		m_SinceHit += dt;
		const bool digs = m_Player.BreakProgress() > 0.0f, fought = std::exchange(m_Fought, false);
		m_Figure.Update(m_Player, dt);
		m_Motion.Update(m_Player, (intent.Break && !m_UseHeld && m_Swing > 0.0f) || digs || fought, intent.Use && !m_UseHeld, dt);
		m_UseHeld = intent.Use;
		m_Motion.Load = m_Burden.What();
		// Chips, as long as it digs.
		m_Chips = digs ? m_Chips + dt : 0.12f;
		if (digs && m_Chips > 0.16f)
		{
			m_Chips = 0.0f;
			const BlockHit& target = m_Player.Target();
			const glm::vec3 at = m_Player.Eye() + m_Player.Forward() * std::max(0.0f, target.Distance - 0.05f);
			m_Debris.Burst(m_World, at, -m_Player.Forward() * 1.2f + glm::vec3(0.0f, 0.8f, 0.0f), 1.1f, 2, ChipsOf(m_World.BlockAt(target.Block), m_World.GetMeta(target.Block), target.Block, 0.035f));
		}
		Spray(dt);
		m_Debris.Update(m_World, dt);
		m_Dangers.Update(m_World, *m_Creatures, m_Player.GetBody().Position, m_Day.Night());
	}

	void GameSession::Spray(float dt)
	{
		constexpr float kHeard = 40.0f;
		const glm::vec3 eye = m_Player.Eye();
		if ((m_FallWait -= dt) <= 0.0f)
		{
			m_FallWait = 1.0f;
			m_Fall = Here().Land->NearestFall(eye, kHeard);
			if (m_Fall && !m_World.TraitsAt(BlockAt(m_Fall->Landing())).Fluid) m_Fall.reset();   // someone stopped it
		}
		const float near = m_Fall ? std::clamp(1.0f - glm::length(m_Fall->Landing() - eye) / kHeard, 0.0f, 1.0f) : 0.0f;
		m_Falling += (near - m_Falling) * std::min(1.0f, dt * 3.0f);
		if (!m_Fall || (m_SprayWait -= dt) > 0.0f) return;
		m_SprayWait = 0.05f;
		const float aside = (m_Dice.Unit() * 2.0f - 1.0f) * (float(m_Fall->Half) + 0.5f);
		const glm::vec3 at = m_Fall->Landing() + glm::vec3(float(m_Fall->Way.y), 0.0f, float(m_Fall->Way.x)) * aside + glm::vec3(float(m_Fall->Way.x), 0.0f, float(m_Fall->Way.y)) * 0.6f;
		if (m_Debris.Count() < 60) m_Debris.Burst(m_World, at + glm::vec3(0.0f, 0.1f, 0.0f), glm::vec3(float(m_Fall->Way.x), 3.0f, float(m_Fall->Way.y)), 1.5f, 2, { m_LineTile, glm::vec3(0.86f, 0.96f, 1.0f), 0.0f, 0.075f });
	}

	std::optional<GameSession::Stronghold> GameSession::Defended() const
	{
		if (m_Here != 0) return std::nullopt;
		const glm::vec3& me = m_Player.GetBody().Position;
		if (const auto hamlet = NearestHamlet(); hamlet && glm::length(glm::vec3(*hamlet) - me) <= Siege::kNear) return Stronghold{ *hamlet + glm::ivec3(0, 1, 0), "hearth" };
		if (const auto sign = Here().Homes.Village(m_World, me, Siege::kNear + 10.0f)) return Stronghold{ *sign, "front door" };
		return std::nullopt;
	}

	bool GameSession::CallRaid()
	{
		const auto place = Defended();
		if (!place) { Tell("Beat it near the hearth of a hamlet, or in a village of three houses"); return false; }
		if (m_Creatures->Great()) { Tell("Not with that thing awake"); return false; }
		return m_Siege.Begin(place->At, place->What);
	}

	void GameSession::Defend(float dt)
	{
		m_Siege.Update(m_World, *m_Creatures, m_Player.GetBody().Position, dt);
		// From the third night on, one out of four has a raid for who is in a hamlet then, or in a village.
		if (m_Here != 0 || m_Siege.On() || m_Omen != Omen::None || m_Day.Night() < 0.9f || m_Day.Day < 3 || m_RaidNight == m_Day.Day) return;
		if (!Defended()) return;
		m_RaidNight = m_Day.Day;
		if (HashCell(m_Day.Day, 17, 0, m_Seed) % 4 == 0) CallRaid();
	}

	void GameSession::Watch(float dt)
	{
		const Omen now = Tonight(), coming = m_Here == 0 ? m_Omens.Coming(m_Day.Day, m_Day.Time) : Omen::None;
		if (coming != m_Coming && coming == Omen::Restless) Tell("The ground hums. This will be a Restless Night");
		if (coming != m_Coming && coming == Omen::Starfall) Tell("The sky is very clear tonight");
		m_Coming = coming;
		const bool dark = m_Here == 0 && m_Day.Night() > 0.5f;
		if (dark && !m_Dark && m_Day.Day == 1) Tell("Night falls. What hunts in the dark keeps away from Lanterns");
		m_Dark = dark;
		if (now != m_Omen)
		{
			if (now != Omen::None)
			{
				m_Beaten = m_Stars = 0;
				m_Gone = false;
				m_NextStar = 6.0f;
				Tell(now == Omen::Restless ? "The Restless Night begins. Beat five, and see the morning" : "Stars are falling. Dig them up where they land");
				if (m_Sounds) m_Sounds->PlayHere(Sound::Bell, 0.6f, now == Omen::Restless ? 0.5f : 1.5f);
			}
			else if (m_Omen == Omen::Restless && !m_Gone && m_Here == 0)
			{
				if (m_Beaten < kToBeat) Tell("The night is over");
				else
				{
					Give({ "poussiere_etoile", 2 });
					Give({ "sel_trempe", 2 });
					Give({ "echo", 1 });
					Tell("You held out the Restless Night  +2 Star Dust  +2 Upgrade Salt  +1 Echo Stone");
					m_Journal.Note(Deed::Endure, "");
					m_Callings.Learn(Calling::Keeper, 30.0f);
					if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.6f);
				}
			}
			m_Omen = now;
		}
		m_Creatures->Restless = now == Omen::Restless;
		m_Creatures->Gentle = m_Here == 0 && m_Day.Day <= 2;
		if (now != Omen::Starfall || m_Stars >= 8 || (m_NextStar -= dt) > 0.0f) return;
		m_NextStar = 14.0f + 16.0f * m_Dice.Unit();
		// Where one looks, more or less, so that it is seen to fall.
		const float facing = std::atan2(m_Player.Forward().x, m_Player.Forward().z), angle = facing + (m_Dice.Unit() - 0.5f) * 1.6f, far = 12.0f + 22.0f * m_Dice.Unit();
		const glm::vec3 player = m_Player.GetBody().Position;
		const int x = int(std::floor(player.x + std::sin(angle) * far)), z = int(std::floor(player.z + std::cos(angle) * far)), ground = Here().Land->GroundHeight(x, z);
		if (ground <= kSeaLevel || !m_World.IsLoaded({ x, ground, z })) { m_NextStar = 0.5f; return; }   // lost in the water: another
		++m_Stars;
		const glm::vec3 to(float(x) + 0.5f, float(ground), float(z) + 0.5f), from = to + glm::vec3(std::cos(facing) * 34.0f, 58.0f, -std::sin(facing) * 34.0f);
		m_Volley->Throw(from, glm::normalize(to - from) * 30.0f, Shot{ .Harm = 14.0f, .Color = { 0.80f, 0.90f, 1.0f }, .As = Shot::Look::Orb, .Weight = 0.0f, .Burst = 2.6f, .Plants = "etoile" });
	}

	void GameSession::FollowVein()
	{
		// One block a frame: the vein runs out under one's eyes, and no frame is heavy.
		if (m_Vein.empty()) return;
		const glm::ivec3 from = m_Vein.back();
		if (m_VeinLeft > 0)
			for (int i = 0; i < 27; ++i)
			{
				const glm::ivec3 at = from + glm::ivec3(i % 3 - 1, i / 3 % 3 - 1, i / 9 - 1);
				if (m_World.GetBlock(at) != m_VeinOf) continue;
				--m_VeinLeft;
				m_Digging = true;
				m_World.Break(at);
				m_Digging = false;
				return;
			}
		m_Vein.pop_back();
	}

	void GameSession::Cut(const glm::ivec3& at, const Block& trunk)
	{
		Inventory& bag = m_Player.Bag();
		if (!m_Cut.empty() || bag.Held().Empty() || !dynamic_cast<const Serpe*>(bag.Held().What)) return;
		const std::optional<Felling> tree = Felling::Of(m_World, at, trunk.Id());
		if (!tree) return;
		// The axe pays for every log now: it cannot bring down more than it has left.
		const std::size_t logs = std::min(tree->Trunk.size(), std::size_t(std::max(0, bag.Held().Lifetime() - bag.Held().Wear - 1)));
		for (std::size_t i = 0; i < logs; ++i) bag.WearOut(bag.Selected());
		if (logs == tree->Trunk.size()) for (auto leaf = tree->Crown.rbegin(); leaf != tree->Crown.rend(); ++leaf) m_Cut.emplace_back(*leaf, m_World.GetBlock(*leaf));
		for (std::size_t i = logs; i-- > 0;) m_Cut.emplace_back(tree->Trunk[i], trunk.Id());
	}

	void GameSession::BringDown()
	{
		// A log a frame, then the leaves, a few at a time: it is seen to fall, and no frame is heavy.
		for (int work = 6; work > 0 && !m_Cut.empty();)
		{
			const auto [at, what] = m_Cut.back();
			m_Cut.pop_back();
			if (m_World.GetBlock(at) != what) continue;   // someone was there before
			const Block& block = m_Blocks.Get(what);
			if (dynamic_cast<const PillarBlock*>(&block) || block.Key() == "chapeau_pied") { m_World.Break(at); work -= 6; continue; }
			--work;
			const BrokenBlock broken{ m_World, at, m_World.GetMeta(at) };
			const std::vector<Drop> drops = block.Leaves(broken, m_Dice);
			m_World.Break(at, true);
			if (m_Dice.Chance(0.12f)) m_Debris.Burst(m_World, glm::vec3(at) + 0.5f, glm::vec3(0.0f, 0.4f, 0.0f), 1.6f, 5, ChipsOf(block, broken.Meta, at, 0.06f));
			for (const Drop& drop : drops) if (drop.Item != block.Key() || m_Dice.Chance(0.12f)) Give(drop);   // few of the leaves themselves: the bag would be full of them
		}
	}

	bool GameSession::CanTake(std::size_t talent) const
	{
		if (m_Talents.Has(talent) || !Talents::Reached(talent, m_Callings)) return false;
		return !m_Talents.Swaps(talent) || m_Player.Bag().CountOf(*m_Items.Find(Tempering::Salt())) > 0;
	}

	bool GameSession::Take(std::size_t talent)
	{
		if (!CanTake(talent)) return false;
		if (m_Talents.Swaps(talent)) m_Player.Bag().Take(*m_Items.Find(Tempering::Salt()), 1);
		m_Talents.Take(talent, m_Callings);
		m_Journal.Note(Deed::Learn, "");
		if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.5f, 1.2f);
		return true;
	}

	namespace { float Rest(const ItemStack& with) { return with.Empty() ? 0.45f : with.What->Rest() * (1.0f - with.Runes().Haste); } }   // between two blows

	float GameSession::Blow(const ItemStack& with) const { return (with.Empty() ? 2.0f : with.What->Strength() * with.Power()) * Might(m_Player.Helped.Blows); }

	void GameSession::Drill(const glm::ivec3& at, float harm)
	{
		m_Practice.Take(at, m_Player.Bag().Held().Empty() ? nullptr : m_Player.Bag().Held().What, harm);
		const glm::vec3 middle = glm::vec3(at) + glm::vec3(0.5f, 0.55f, 0.5f);
		m_Debris.Burst(m_World, middle - m_Player.Forward() * 0.35f, -m_Player.Forward() + glm::vec3(0.0f, 1.0f, 0.0f), 1.8f, 6, { m_LineTile, glm::vec3(0.96f, 0.82f, 0.48f), 0.0f, 0.03f });
		if (m_Sounds) m_Sounds->Play(Sound::BreakFibre, middle, 0.6f, 1.1f + 0.2f * m_Dice.Unit());
	}

	PlayerIntent GameSession::Fight(PlayerIntent intent, float dt)
	{
		m_StrikeWait = std::max(0.0f, m_StrikeWait - dt);
		m_Swing = intent.Break && !m_Swinging ? 0.25f : std::max(0.0f, m_Swing - dt);   // a blow just begun
		m_Swinging = intent.Break;
		if (m_Swing > 0.0f && m_Volley->Return(m_Player.Eye(), m_Player.Forward(), 3.4f, Might(m_Player.Helped.Blows)))
		{
			m_Swing = 0.0f;
			m_StrikeWait = 0.3f;
			if (m_Sounds) m_Sounds->PlayHere(Sound::Strike, 0.8f, 1.5f);
		}
		if (!intent.Break) return intent;
		const BlockHit& wall = m_Player.Target();
		const ItemStack& with = m_Player.Bag().Held();
		const float reach = with.Empty() ? 3.6f : with.What->Reach();
		Creature* aimed = m_Creatures->Aimed(m_Player.Eye(), m_Player.Forward(), wall.Hit ? std::min(wall.Distance, reach) : reach);
		if (!aimed && wall.Hit && !intent.Dive && wall.Distance <= reach && dynamic_cast<const DummyBlock*>(&m_World.BlockAt(wall.Block)))
		{
			intent.Break = false;
			if (m_StrikeWait > 0.0f) return intent;
			m_StrikeWait = Rest(with);
			m_Fought = true;
			Drill(wall.Block, Blow(with));
			return intent;
		}
		if (!aimed || aimed == m_Creatures->Ridden) return intent;
		intent.Break = false;   // not the block behind it
		if (aimed->IsFriend()) return intent;
		if (m_StrikeWait > 0.0f) return intent;
		m_StrikeWait = Rest(with);
		const glm::vec3 aimedAt = aimed->GetBody().Position;
		m_Fought = true;
		Inventory& bag = m_Player.Bag();
		Struck(*aimed);
		m_Creatures->Mark(*aimed);
		const float dazes = with.Empty() ? 0.0f : with.What->Dazes(), more = aimed->Dazed() && !with.Empty() ? with.What->OnDazed() : 1.0f;
		const RunePower& rune = with.Runes();
		const float harm = Blow(with) * more;
		if (rune.Leech > 0.0f) m_Player.Health().Feed(0.0f, std::min(harm, aimed->Vigour()) * rune.Leech);
		if (rune.Burn > 0.0f || rune.Chill > 0.0f) aimed->Afflict(rune.Burn, rune.Chill);
		m_HitFell = m_Creatures->Strike(*aimed, harm, m_Player.GetBody().Position);
		if (!m_HitFell && dazes > 0.0f) aimed->Daze(m_Player.GetBody().Position, dazes, false);
		if (const float sweeps = bag.Held().Empty() ? 0.0f : bag.Held().What->Sweeps(); sweeps > 0.0f)
			m_Creatures->StrikeAround(aimedAt + glm::vec3(0.0f, 0.5f, 0.0f), 2.2f, bag.Held().What->Strength() * bag.Held().Power() * sweeps * Might(m_Player.Helped.Blows), 0.0f, 0.0f, aimed);
		if (m_Sounds) m_Sounds->Play(Sound::Strike, aimedAt, 0.8f, 0.9f + 0.2f * m_Dice.Unit());
		bag.WearOut(bag.Selected());
		return intent;
	}

	void GameSession::Live(float dt)
	{
		if (m_Player.LastOpened() == Station::Hearth) { m_Camp = m_Player.GetBody().Position; m_CampRealm = m_Here; }
		m_Callings.Visit(BlockAt(m_Player.GetBody().Position));
		const auto* mantle = dynamic_cast<const Mantle*>(m_Player.Worn.What);
		m_Player.Glides = mantle && mantle->Glides();
		m_Player.Health().Insulation = 1.0f - (1.0f - (mantle ? mantle->Insulation() : 0.0f)) * (1.0f - m_Player.Helped.Insulation);
		m_Player.Health().Lungs = m_Creatures->Ridden && m_Creatures->Ridden->Swims() ? 1.0f : m_Player.Helped.Lungs;
		m_Player.Health().Ballast = m_Player.Helped.Ballast;
		m_Player.Health().Warding = 1.0f - (1.0f - (mantle ? mantle->Warding() : 0.0f)) * (1.0f - m_Callings.Endurance()) * (1.0f - m_Player.Helped.Warding);
		if (m_Player.Helped.Mends > 0.0f) m_Player.Health().Feed(0.0f, m_Player.Helped.Mends * dt);
		if (m_Player.GetBody().OnGround()) m_Firm = m_Player.GetBody().Position;
		if (const LostBags::Found found = Here().Lost.Collect(m_Player.GetBody().Position, m_Player.Bag()); found != LostBags::Found::Nothing)
		{
			Tell(found == LostBags::Found::All ? "You have your things back" : "The bag is full: the rest of your things is still here");
			if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.4f);
		}
		if (m_Player.Flying) return;   // flying is for building in peace
		const Body& body = m_Player.GetBody();
		const glm::ivec3 head = BlockAt(m_Player.Eye());
		const std::uint8_t light = m_World.GetLight(head);
		Surroundings around;
		around.Night = Night();
		around.Heat = Here().Land->BiomeAt(head.x, head.z).Heat;
		if (m_Here == 0 && head.y > TerraceGenerator::kTreeLine) around.Heat = std::max(-0.8f, around.Heat - float(head.y - TerraceGenerator::kTreeLine) / 60.0f);   // colder and colder on the way up
		around.Lamp = float(light & 15) / 15.0f;
		around.Sheltered = (light >> 4) < 12 || m_World.RoofOver(head.x, head.z) > m_Player.Eye().y;
		around.Weather = m_Weather->WarmthRate();
		around.InWater = body.InFluid() && !body.InHot() && !m_Player.Seated;
		around.HeadInWater = m_World.TraitsAt(head).Fluid;
		m_Scald -= dt;
		if (body.InHot() && !m_Player.Helped.Fireproof && m_Scald <= 0.0f) { m_Player.Health().Hurt(11.0f); m_Scald = 0.5f; }
		m_Player.Health().Update(around, dt);
		if (m_Player.Health().Fainted()) WakeAtCamp();
	}

	std::vector<const Recipe*> GameSession::Offers(Station station) const
	{
		if (station == Station::Barter) return Here().Homes.Offers(m_Host, m_Items);
		std::vector<const Recipe*> all = m_Recipes.At(station);
		if (station != Station::Trade) return all;
		constexpr std::size_t kToday = 6;
		Random dice(HashCell(m_Day.Day, 3, 0, m_Seed));
		for (std::size_t i = 0; i < std::min(kToday, all.size()); ++i) std::swap(all[i], all[std::size_t(dice.Range(int(i), int(all.size()) - 1))]);
		all.resize(std::min(kToday, all.size()));
		return all;
	}

	PlayerIntent GameSession::Drive(PlayerIntent intent, float dt)
	{
		Fleet& fleet = Here().Vehicles;
		if (!intent.Use) m_Boarding = false;
		if (fleet.Driven)
		{
			if (intent.Dive || intent.ToggleFlight) { Dismount(); intent.Dive = false; }
			return intent;
		}
		if (m_Player.Riding() || !(intent.Use || intent.Break)) return intent;
		if (m_Boarding) { intent.Use = false; return intent; }
		const BlockHit& wall = m_Player.Target();
		// What it stands on does not hide it.
		Vehicle* aimed = fleet.Aimed(m_Player.Eye(), m_Player.Forward(), wall.Hit ? std::min(wall.Distance + 0.2f, 4.0f) : 4.0f);
		if (!aimed) return intent;
		if (intent.Break)
		{
			intent.Break = false;
			if (m_StrikeWait > dt) return intent;
			m_StrikeWait = 0.45f;
			const std::string key = aimed->Key();
			if (m_Player.Bag().Add(*m_Items.Find(key), 1) > 0) { Tell("The bag is full"); return intent; }
			if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.6f, 0.8f);
			fleet.Remove(*aimed);
			return intent;
		}
		m_Boarding = true;
		intent.Use = false;
		m_Player.Flying = false;
		m_Player.Seated = true;
		fleet.Driven = aimed;
		m_Player.Yaw = aimed->Yaw;
		m_Journal.Note(Deed::Ride, aimed->Key());
		Tell("Ctrl to get out");
		return intent;
	}

	void GameSession::Roll(const PlayerIntent& intent, float dt)
	{
		Fleet& fleet = Here().Vehicles;
		if (const auto [key, at] = m_Player.TakeLaunched(); !key.empty() && !fleet.Put(key, at, m_Player.Yaw)) { Give({ key, 1 }); Tell("There are too many already"); }
		Steering steering{ intent.Walk, { -std::sin(m_Player.Yaw), 0.0f, -std::cos(m_Player.Yaw) } };
		const float turned = fleet.Update(m_World, steering, dt);
		if (!fleet.Driven) { if (!m_Player.Flying) fleet.Shove(m_Player.GetBody(), dt); return; }
		m_Player.Yaw = std::remainder(m_Player.Yaw + turned, 6.2831853f);
		m_Player.GetBody().Position = fleet.Driven->GetBody().Position + glm::vec3(0.0f, fleet.Driven->Seat(), 0.0f);
		m_Player.GetBody().Velocity = glm::vec3(0.0f);
	}

	void GameSession::TieOrRide(const glm::ivec3& post)
	{
		Ziplines& ropes = Here().Ropes;
		if (ropes.Riding()) return;
		const ItemStack& held = m_Player.Bag().Held();
		if (held.Empty() || held.What->Key() != "corde")
		{
			if (m_Player.Riding() || m_Player.Seated) { Tell("Get down first"); return; }
			if (!ropes.Take(post, m_Player.Forward())) { Tell("No rope here yet: use it with a Rope in hand, then use another post"); return; }
			m_Player.Flying = false;
			m_Player.Carried = true;
			m_LeapReady = false;
			m_Player.LetGo();
			m_Player.GetBody().Position = ropes.Start();
			m_Journal.Note(Deed::Ride, "poteau_corde");
			if (m_Sounds) m_Sounds->PlayHere(Sound::Throw, 0.6f, 0.8f);
			Tell("Jump to let go");
			return;
		}
		if (!m_Tying || m_TyingRealm != m_Here || m_World.BlockAt(*m_Tying).GetStation() != Station::Zipline)
		{
			m_Tying = post;
			m_TyingRealm = m_Here;
			Tell("Now use the other post, up to " + std::to_string(int(Ziplines::kLongest)) + " blocks away: a Rope for every " + std::to_string(Ziplines::kBlocksARope) + " blocks");
			if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.5f, 1.2f);
			return;
		}
		const glm::ivec3 from = *m_Tying;
		switch (ropes.Allows(m_World, from, post, Body()))
		{
		case Ziplines::Refusal::Same: m_Tying.reset(); Tell("The rope is untied"); return;
		case Ziplines::Refusal::Short: Tell("The two posts are too close"); return;
		case Ziplines::Refusal::Long: m_Tying = post; Tell("The first post is too far: the rope starts from here now"); return;
		case Ziplines::Refusal::Already: m_Tying.reset(); Tell("There is a rope between these two already"); return;
		case Ziplines::Refusal::Many: Tell("No more ropes can be tied here"); return;
		case Ziplines::Refusal::Blocked: Tell("Something is in the way. Put the posts higher, or closer to the edge"); return;
		case Ziplines::Refusal::None: break;
		}
		const int ropesFor = Ziplines::RopesFor(from, post);
		const Item& rope = *held.What;
		if (const int own = m_Player.Bag().CountOf(rope); own < ropesFor) { Tell("It takes " + std::to_string(ropesFor) + " Rope, you have " + std::to_string(own)); return; }
		m_Player.Bag().Take(rope, ropesFor);
		ropes.Tie(from, post);
		m_Tying.reset();
		if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.7f, 0.9f);
		Tell("The zipline is ready: use a post with anything else in hand");
	}

	void GameSession::Slide(const PlayerIntent& intent, float dt)
	{
		if (m_RopesBack > 0) Give({ "corde", std::exchange(m_RopesBack, 0) });
		Ziplines& ropes = Here().Ropes;
		if (!ropes.Riding()) { m_Player.Carried = false; return; }
		Body& body = m_Player.GetBody();
		// Its legs may be over an edge: it gets off on it, not in it.
		const auto off = [&] { m_Player.Carried = false; for (int i = 0; i < 8 && body.Overlaps(m_World, body.Position); ++i) body.Position.y += 0.1f; };
		// Flown away, fainted, or gone elsewhere since.
		if (!m_Player.Carried || m_Player.Flying) { ropes.LetGo(); m_Player.Carried = false; return; }
		if (!intent.Jump) m_LeapReady = true;
		if ((intent.Jump && m_LeapReady) || intent.Dive)
		{
			ropes.LetGo();
			off();
			if (intent.Jump) body.Velocity.y = std::max(body.Velocity.y, 0.0f) + 7.0f;
			return;
		}
		switch (ropes.Update(m_World, body, dt))
		{
		case Ziplines::Going::Arrived: if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.6f, 0.8f); off(); break;
		case Ziplines::Going::Blocked: Tell("Something is in the way"); off(); break;
		default: break;
		}
	}

	void GameSession::Advise(float dt)
	{
		constexpr float kEvery = 0.5f;
		if ((m_SinceAdvice += dt) < kEvery) return;
		const Inventory& bag = m_Player.Bag();
		const ItemStack& held = bag.Held();
		Situation now;
		now.Has = [&](const char* key) { const Item* item = m_Items.Find(key); return item ? bag.CountOf(*item) : 0; };
		now.Night = Night();
		now.Warmth = m_Player.Health().Warmth();
		now.Vigour = m_Player.Health().Vigour();
		now.Breath = m_Player.Health().Breath();
		now.Free = 0;
		for (int slot = 0; slot < bag.Slots(); ++slot) now.Free += bag.At(slot).Empty();
		now.Held = held.What;
		if (!held.Empty() && held.What->Lifetime() > 0) now.Left = 1.0f - float(held.Wear) / float(held.Lifetime());
		if (m_Player.Target().Hit && m_Player.BreakProgress() > 0.0f) now.Digging = &m_World.BlockAt(m_Player.Target().Block);
		if (const std::optional<glm::ivec3> hamlet = NearestHamlet()) now.Hamlet = glm::distance(glm::vec2(hamlet->x, hamlet->z), glm::vec2(m_Player.GetBody().Position.x, m_Player.GetBody().Position.z)) < 40.0f;
		now.Outside = m_Here == 0;
		m_Tips.Update(now, m_SinceAdvice);
		m_SinceAdvice = 0.0f;
	}

	void GameSession::Aim(float dt)
	{
		if ((m_NextAim -= dt) > 0.0f) return;
		m_NextAim = 1.0f;
		m_Journal.Look([this](const char* key) { const Item* item = m_Items.Find(key); return item ? m_Player.Bag().CountOf(*item) : 0; });
		m_Journal.Note(Deed::Reach, BiomeName());
		if (m_Here == 1) m_Journal.Note(Deed::Reach, "Upper Fold");
		if (m_Here == 2) m_Journal.Note(Deed::Reach, "The Kiln");
		const int due = m_Journal.Due();
		if (due < 0) return;
		// Its reward waits for a place in the bag.
		bool room = false;
		for (int slot = 0; slot < m_Player.Bag().Slots(); ++slot) room |= m_Player.Bag().At(slot).Empty();
		if (!room) return;
		const Goal& goal = Journal::All()[std::size_t(due)];
		m_Journal.Finish(due);
		Give(goal.Reward);
		const Item* reward = m_Items.Find(goal.Reward.Item);
		Tell("Goal reached: " + std::string(goal.Title) + (reward ? "  +" + std::to_string(goal.Reward.Count) + " " + reward->Name() : ""));
		if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.5f, 1.1f);
		m_NextAim = 3.0f;   // the next one a little later
	}

	void GameSession::Dismount()
	{
		Here().Ropes.LetGo();
		m_Player.Carried = false;
		if (Fleet& fleet = Here().Vehicles; fleet.Driven)
		{
			// Beside it where one can stand, else above it.
			const Body& left = fleet.Driven->GetBody();
			Body& body = m_Player.GetBody();
			glm::vec3 out = left.Position + glm::vec3(0.0f, left.Height, 0.0f);
			for (int i = 0; i < 24; ++i)
			{
				const float angle = m_Player.Yaw + 1.5708f + 0.7854f * float(i % 8), lift = i < 8 ? 0.02f : i < 16 ? 1.02f : -0.6f;
				const glm::vec3 there = left.Position + glm::vec3(-std::sin(angle) * 1.25f, lift, -std::cos(angle) * 1.25f);
				if (body.Overlaps(m_World, there) || !m_World.TraitsAt(BlockAt(there - glm::vec3(0.0f, 1.0f, 0.0f))).Solid) continue;
				out = there;
				break;
			}
			body.Position = out;
			body.Velocity = glm::vec3(0.0f);
			m_Player.Seated = false;
			fleet.Driven = nullptr;
			m_Boarding = true;
		}
		m_Player.Ride(m_World, 0.0f);
		m_Creatures->Ridden = nullptr;
	}

	PlayerIntent GameSession::Meet(PlayerIntent intent)
	{
		if (m_Player.Riding() && !Here().Vehicles.Driven)
		{
			// In the water Ctrl goes down first: one gets down on the bottom, or on the bank.
			const Body& body = m_Player.GetBody();
			const bool swims = m_Creatures->Ridden && m_Creatures->Ridden->Swims();
			if (intent.ToggleFlight || (swims ? body.OnGround() && (intent.Dive || !body.InFluid()) : intent.Dive || body.InFluid())) { Dismount(); intent.Dive = false; }
		}
		if (!intent.Use) { m_Meeting = false; return intent; }
		if (m_Meeting) { intent.Use = false; return intent; }
		const BlockHit& wall = m_Player.Target();
		Creature* met = m_Creatures->Aimed(m_Player.Eye(), m_Player.Forward(), wall.Hit ? std::min(wall.Distance, 4.0f) : 4.0f);
		if (!met || met == m_Creatures->Ridden) return intent;
		const CreatureKind* kind = m_Creatures->KindOf(*met);
		const ItemStack& held = m_Player.Bag().Held();
		if (met->Opens() == Station::Errand)
		{
			const glm::ivec2 square(int(std::floor(met->Home.x / float(Hamlet::kSpacing))), int(std::floor(met->Home.z / float(Hamlet::kSpacing))));
			m_Talking = { square.x, square.y, met->House };
			if (const auto from = m_Errands.Reach(square)) Tell("The parcel from " + Errands::NameOf(*from) + " is delivered");
		}
		if (met->Opens() == Station::Barter) { if (const auto sign = Here().Homes.SignOf(*met)) m_Host = *sign; else return intent; }
		if (met->Opens() != Station::Hand) m_Player.Open(met->Opens(), BlockAt(met->GetBody().Position));
		else if (const auto* collar = met->IsFriend() && !held.Empty() ? dynamic_cast<const Collar*>(held.What) : nullptr)
		{
			if (met->Tie.Collar >= collar->Grade()) Tell("Your " + kind->Name + " already wears one as good");
			else
			{
				met->Tie.Collar = collar->Grade();
				Tell("Your " + kind->Name + " bites harder");
				m_Player.Bag().TakeOne(m_Player.Bag().Selected());
			}
		}
		else if (met->IsFriend() && (intent.Dive || (held.Empty() && met->Saddle() <= 0.0f)))
		{
			Bond& tie = met->Tie;
			tie.Does = Bond::Order((int(tie.Does) + 1) % 3);
			tie.Post = met->GetBody().Position;
			tie.Realm = m_Here;
			Tell("Your " + kind->Name + " (rank " + std::to_string(tie.Rank()) + ") " + tie.Told());
			if (m_Sounds) m_Sounds->Play(Sound::Note, tie.Post, 0.5f, 1.0f + 0.2f * float(tie.Does));
		}
		else if (met->IsFriend())
		{
			if (met->Saddle() <= 0.0f || m_Player.Riding() || m_Player.Flying || (met->Swims() && !m_Player.GetBody().InFluid())) return intent;
			if (!m_Player.Ride(m_World, met->Saddle(), met->SureFooted())) Tell("There is no room to ride here");
			else { m_Creatures->Ridden = met; m_Journal.Note(Deed::Ride, kind->Key); if (Body& body = m_Player.GetBody(); !body.Overlaps(m_World, met->GetBody().Position)) body.Position = met->GetBody().Position; Tell(met->SureFooted() ? "No fall can hurt you on its back. Ctrl to get down" : met->Swims() ? "Its garden gives you air. Ctrl on the bottom to get down" : "Ctrl to get down"); }
		}
		else if (met->Elite() && *met->Craves()) Tell("This one cannot be tamed");
		else if (*met->Craves() && !held.Empty() && held.What->Key() == met->Craves())
		{
			if (m_Creatures->Friends() >= Population::kMostFriends) Tell("You cannot look after more friends");
			else
			{
				m_Player.Bag().TakeOne(m_Player.Bag().Selected());
				if (m_Sounds) m_Sounds->Play(Sound::Eat, met->GetBody().Position, 0.6f, 1.2f);
				if (met->Feed()) { m_Journal.Note(Deed::Tame, kind->Key); Tell("The " + kind->Name + " will follow you from now on"); m_Callings.Learn(Calling::Keeper, 12.0f); }
				else Tell("The " + kind->Name + " trusts you a little more");
			}
		}
		else return intent;
		m_Meeting = true;
		intent.Use = false;
		return intent;
	}

	void GameSession::Accompany(float dt)
	{
		if (m_Creatures->Ridden) m_Creatures->Ridden->Carry(m_Player.GetBody().Position, m_Player.Yaw + 3.14159f, dt);
		if ((m_NextShed -= dt) > 0.0f) return;
		m_NextShed = 90.0f;
		m_Creatures->EachFriend([&](const Creature& who, const CreatureKind& kind)
		{
			if (!*who.Sheds()) return;
			Give({ who.Sheds(), 1 });
			Tell("Your " + kind.Name + " leaves you something");
		});
	}

	void GameSession::Give(const Drop& drop)
	{
		const Item* item = m_Items.Find(drop.Item);
		if (item && m_Player.Bag().Add(*item, drop.Count) > 0) Tell("The bag is full");
	}

	void GameSession::Haul(float dt)
	{
		Here().Goods.Update(m_World, dt);
		Here().Kept.Update(m_World, *m_Creatures, m_Items, m_Player.GetBody().Position, dt);
		Here().Homes.Update(m_World, *m_Creatures, m_Items, m_Player.GetBody().Position, m_Day.Day, dt);
		if (!m_Player.Flying) Freight::Carry(m_World, m_Player.GetBody(), m_Sinks, dt);
		m_Creatures->Each([&](Body& body) { Freight::Carry(m_World, body, false, dt); });
	}

	std::vector<Inventory*> GameSession::ChestsBy(const glm::vec3& at)
	{
		std::vector<std::pair<float, Inventory*>> near;
		for (auto& [where, kept] : Here().Shelves)
		{
			const glm::ivec3 there(where[0], where[1], where[2]);
			const float far = glm::length(glm::vec3(there) + 0.5f - at);
			if (far <= kNearChests && KeepsThings(m_World.BlockAt(there).GetStation())) near.emplace_back(far, &kept);
		}
		std::sort(near.begin(), near.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
		std::vector<Inventory*> chests;
		for (const auto& [far, kept] : near) chests.push_back(kept);
		return chests;
	}

	std::vector<Reminders::Need> GameSession::NeedsOf(const Recipe& recipe)
	{
		std::vector<const Inventory*> all{ &m_Player.Bag() };
		for (const Inventory* chest : ChestsBy(m_Player.GetBody().Position)) all.push_back(chest);
		return Reminders::Needs(recipe, all);
	}

	void GameSession::PutAway()
	{
		int things = 0, chests = 0;
		for (Inventory* chest : ChestsBy(m_Player.GetBody().Position))
			if (const int gone = m_Player.Bag().Match(*chest, Inventory::kBelt); gone > 0) { things += gone; ++chests; }
		if (things == 0) { Tell("No chest near by has room for more of what is in the bag"); return; }
		if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.5f, 1.1f);
		Tell(std::to_string(things) + (things > 1 ? " things" : " thing") + " put away in " + std::to_string(chests) + (chests > 1 ? " chests" : " chest"));
	}

	StorageNetwork& GameSession::NetworkAt(const glm::ivec3& at)
	{
		Seen& seen = m_Networks[{ at.x, at.y, at.z }];
		if (seen.When >= 0.0f && m_Time - seen.When <= 0.25f) return seen.What;
		if (m_World.BlockAt(at).Conducts()) seen.What = StorageNetwork(m_World, at, Here().Goods.ChestAt);
		else
		{
			std::vector<Inventory*> near;
			for (auto& [where, kept] : Here().Shelves)
			{
				const glm::ivec3 there(where[0], where[1], where[2]);
				if (glm::length(glm::vec3(there - at)) <= kNearChests && KeepsThings(m_World.BlockAt(there).GetStation())) near.push_back(&kept);
			}
			seen.What = StorageNetwork(std::move(near));
		}
		seen.When = m_Time;
		return seen.What;
	}

	void GameSession::ToggleDangers()
	{
		m_Dangers.Show(!m_Dangers.Shown());
		Tell(m_Dangers.Shown() ? "Creatures can come: red now, yellow at night" : "Danger marks are off");
	}

	bool GameSession::Pick(const glm::ivec3& at)
	{
		const std::uint8_t meta = m_World.GetMeta(at);
		const auto* crop = dynamic_cast<const CropBlock*>(&m_World.BlockAt(at));
		if (!crop || meta < CropBlock::kRipe) return false;
		const std::vector<Drop> found = crop->Pick({ m_World, at, meta }, m_Dice);
		Inventory after = m_Player.Bag();
		for (const Drop& drop : found)
			if (const Item* item = m_Items.Find(drop.Item); item && after.Add(*item, drop.Count) > 0) { Tell("The bag is full"); m_Picking = false; return true; }   // it waits
		m_Debris.Burst(m_World, glm::vec3(at) + 0.5f, glm::vec3(0.0f, 0.8f, 0.0f), 1.6f, 8, ChipsOf(*crop, meta, at, 0.05f));
		m_Picking = true;
		if (!m_World.SetBlock(at, crop->Id(), 0)) return true;
		for (const Drop& drop : found) Give(drop);
		if (m_Sounds) m_Sounds->Play(Sound::StepEarth, glm::vec3(at) + 0.5f, 0.7f, 1.3f);
		return true;
	}

	PlayerIntent GameSession::Bear(PlayerIntent intent)
	{
		const bool pressed = intent.Use && !m_BearUse;
		m_BearUse = intent.Use;
		if (!intent.Use) m_Bearing = false;
		const BlockHit& target = m_Player.Target();
		if (m_Burden.Any())
		{
			if (pressed)
			{
				m_Bearing = true;
				UseContext context{ m_World, target, m_Player.GetBody().Low(), m_Player.GetBody().High() };
				context.Forward = m_Player.Forward();
				if (m_Burden.PutDown(context, [this](const glm::ivec3& at) -> Inventory& { return ShelfAt(at); }))
				{
					m_Networks.clear();
					if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.7f, 0.8f);
				}
				else Tell("There is no room for it there");
			}
			intent.Break = intent.Run = false;
		}
		else if (pressed && intent.Dive && target.Hit && m_Player.Bag().Held().Empty() && !m_Player.Riding() && KeepsThings(m_World.BlockAt(target.Block).GetStation()))
		{
			m_Bearing = true;
			const Block& block = m_World.BlockAt(target.Block);
			if (const Item* what = m_Items.Find(block.Key()))
			{
				m_Burden.Lift(*what, ShelfAt(target.Block));
				Here().Shelves.erase({ target.Block.x, target.Block.y, target.Block.z });
				m_World.SetBlock(target.Block, block.Traits().Wet ? m_Blocks.Find("eau") : kAir);
				m_Networks.clear();   // they knew the chest that was there
				Tell("You carry the " + what->Name() + ". Right click to put it down");
			}
		}
		if (m_Bearing) intent.Use = false;
		return intent;
	}

	PlayerIntent GameSession::Collect(PlayerIntent intent)
	{
		if (!intent.Use) { m_Collecting = m_Using = m_Picking = false; return intent; }
		const bool pressed = !std::exchange(m_Using, true);   // else it is the press that has just put the block there
		if (const ItemStack& held = m_Player.Bag().Held(); !m_Collecting && !held.Empty() && held.What->Key() == "terminal_poche")
		{
			m_Collecting = true;
			if (!m_Terminal) Tell("Use a Storage Terminal once to link this to it");
			else if (m_TerminalRealm != m_Here || !m_World.IsLoaded(*m_Terminal)) Tell("Too far from the Storage Terminal");
			else if (m_World.BlockAt(*m_Terminal).GetStation() != Station::Network) Tell("That Storage Terminal is gone");
			else m_Player.Open(Station::Network, *m_Terminal);
		}
		const BlockHit& target = m_Player.Target();
		if ((m_Picking || (pressed && !m_Collecting)) && target.Hit && !intent.Dive && Pick(target.Block)) m_Collecting = true;
		if (pressed && !m_Collecting && target.Hit && !intent.Dive && dynamic_cast<const CrafterBlock*>(&m_World.BlockAt(target.Block)))
		{
			m_Collecting = true;
			if (const ItemStack& held = m_Player.Bag().Held(); held.Empty()) Tell("Use it with a thing in hand, to choose what it makes");
			else if (Here().Goods.Order(target.Block, *held.What)) Tell("It makes " + held.What->Name() + " now");
			else Tell("Nobody knows how to make that");
		}
		if (pressed && !m_Collecting && target.Hit && !intent.Dive && m_World.BlockAt(target.Block).GetStation() == Station::Barrel)
		{
			m_Collecting = true;
			const Barrels::Outcome done = Barrels::Use(ShelfAt(target.Block), m_Player.Bag(), intent.Run);
			if (done.Moved && m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.4f, 1.2f);
			if (!done.Moved) Tell(done.Told);   // else one reads it on the barrel
		}
		if (pressed && !m_Collecting && target.Hit && !intent.Dive && m_World.BlockAt(target.Block).GetStation() == Station::Stand)
		{
			m_Collecting = true;
			const Stands::Outcome done = Stands::Use(ShelfAt(target.Block), m_Player.Bag());
			if (done.Moved && m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.4f, 1.4f);
			if (!done.Moved) Tell(done.Told);
		}
		if (!m_Collecting && target.Hit)
			if (const ItemStack what = Here().Goods.TakeAt(target.Block); !what.Empty())
			{
				if (!m_Player.Bag().Put(what)) { Here().Goods.Load(m_World, target.Block, what); Tell("The bag is full"); }
				else if (m_Sounds) m_Sounds->PlayHere(Sound::Build, 0.4f, 1.3f);
				m_Collecting = true;
			}
		if (m_Collecting) intent.Use = false;
		return intent;
	}

	void GameSession::Settle(float dt)
	{
		if ((m_NextSettle -= dt) > 0.0f) return;
		m_NextSettle = 1.0f;
		const auto hamlet = NearestHamlet();
		if (!hamlet || glm::length(glm::vec3(*hamlet) - m_Player.GetBody().Position) > 60.0f) return;
		const CreatureKind& kind = *m_Creatures->Find("tierfolk");
		Body room;
		room.Width = kind.Width;
		room.Height = kind.Height;
		for (int house = 0; house < Hamlet::kHouses; ++house)
		{
			if (!Here().Land->HouseOf(*hamlet, house)) continue;
			const glm::ivec2 spot = Hamlet::Spot(house);   // between the house and the hearth
			const int x = hamlet->x + spot.x * 8 / Hamlet::kRing, z = hamlet->z + spot.y * 8 / Hamlet::kRing;
			glm::vec3 home(float(x) + 0.5f, float(Here().Land->GroundHeight(x, z) + 1), float(z) + 0.5f);
			if (m_Creatures->IsAbout(home) || !m_World.IsLoaded(BlockAt(home))) continue;
			glm::vec3 at = home + glm::vec3(0.0f, 0.05f, 0.0f);
			for (int up = 0; up < 12 && room.Overlaps(m_World, at); ++up) at.y += 1.0f;
			Creature& who = m_Creatures->Add(kind, at);
			who.House = house;
			who.Home = home;
		}
	}

	bool GameSession::FinishErrand()
	{
		const auto thanks = m_Errands.Finish(m_Talking, m_Player.Bag(), m_Items);
		if (!thanks) return false;
		for (const Drop& drop : *thanks) Give(drop);
		m_Callings.Learn(Calling::Wanderer, 10.0f);
		m_Journal.Note(Deed::Help, "");
		if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.5f, 1.2f);
		return true;
	}

	std::string GameSession::Describe(const Errand& errand) const
	{
		const std::string times = " x" + std::to_string(errand.Count);
		switch (errand.What)
		{
		case Errand::Kind::Bring: { const Item* item = m_Items.Find(errand.Of); return "Bring " + (item ? item->Name() : errand.Of) + times; }
		case Errand::Kind::Cull: { const CreatureKind* kind = m_Creatures->Find(errand.Of); return "Bring down " + (kind ? kind->Name : errand.Of) + times; }
		case Errand::Kind::Open: return "Open a Guarded Chest";
		case Errand::Kind::Carry: break;
		}
		const auto there = HamletIn(errand.To);
		if (!there || m_Here != 0) return "Carry a parcel to another hamlet";
		const glm::vec3 way = glm::vec3(*there) - m_Player.GetBody().Position;
		static const char* const winds[] = { "north", "north-east", "east", "south-east", "south", "south-west", "west", "north-west" };
		const int wind = int(std::lround(std::atan2(way.x, -way.z) / 0.7853982f)) & 7;
		return "Carry a parcel " + std::to_string(int(glm::length(glm::vec2(way.x, way.z)))) + " blocks " + winds[wind];
	}

	glm::vec3 GameSession::Hand() const
	{
		const glm::vec3 ahead = m_Player.Forward(), right(std::cos(m_Player.Yaw), 0.0f, -std::sin(m_Player.Yaw));
		return m_Player.Eye() + ahead * 0.55f + right * 0.45f - glm::vec3(0.0f, 0.60f, 0.0f);
	}

	Waters GameSession::WatersAt(const glm::ivec3& at) const
	{
		return { m_Here == 1, m_Here == 0 && at.y < kSeaLevel - 6, Here().Land->BiomeAt(at.x, at.z).Heat, Night() };
	}

	void GameSession::Fish(float dt)
	{
		Inventory& bag = m_Player.Bag();
		if (bag.Held().Empty() || !dynamic_cast<const DriftLine*>(bag.Held().What)) m_Angling.Cut();   // put away
		if (m_Player.TakeLine())
		{
			if (m_Sounds) m_Sounds->PlayHere(Sound::Throw, 0.5f, 0.8f);
			if (!m_Angling.IsOut()) m_Angling.Throw(m_Player.Eye(), m_Player.Forward());
			else
			{
				const glm::ivec3 at = BlockAt(m_Player.GetBody().Position);
				const std::string caught = m_Angling.Pull(WatersAt(at));
				if (const Item* item = m_Items.Find(caught))
				{
					Give({ caught, 1 });
					Tell("You bring up: " + item->Name());
					m_Callings.Learn(Calling::Wanderer, 4.0f);
					bag.WearOut(bag.Selected());
				}
			}
		}
		m_Angling.Update(m_World, Hand(), dt);
	}

	void GameSession::Ward(const PlayerIntent& intent)
	{
		const glm::vec3 at = m_Player.GetBody().Position;
		if (m_Warded)
		{
			const glm::vec3 kept = glm::vec3(*m_Warded) + 0.5f;
			if (glm::length(at - kept) > 34.0f)   // left: they go back to sleep, and the seal holds
			{
				m_Creatures->DismissKeepers();
				m_Warded.reset();
			}
			else if (m_Creatures->Keepers() == 0)
			{
				m_World.SetBlock(*m_Warded, m_Blocks.Find("reliquaire_ouvert"));
				if (m_Sounds) m_Sounds->Play(Sound::Bell, kept, 0.7f, 1.5f);
				Tell("The chest is unlocked: break it open");
				m_Warded.reset();
			}
		}
		const BlockHit& target = m_Player.Target();
		const bool asked = m_Player.LastOpened() == Station::Ward;
		if (asked) m_Player.TakeOpened();
		if (!asked && !(intent.Break && target.Hit && m_World.BlockAt(target.Block).GetStation() == Station::Ward)) return;
		if (m_Warded) { Tell("Its guards still stand"); return; }
		if (m_Player.Flying) { Tell("It only opens to those who walk"); return; }

		// Who keeps it depends on where it lies.
		const glm::ivec3 seal = asked ? m_Player.OpenedAt() : target.Block;
		std::vector<const char*> keepers = { "veilleur", "esquille", "esquille" };
		if (m_Here == 1) keepers = { "plieuse", "plieuse" };
		else if (seal.y < kSeaLevel - 6) keepers = { "veilleur", "veilleur", "esquille", "esquille" };
		int turn = m_Dice.Range(0, 7);
		for (const char* key : keepers)
		{
			const CreatureKind& kind = *m_Creatures->Find(key);
			Body room;
			room.Width = kind.Width;
			room.Height = kind.Height;
			for (int i = 0; i < 72; ++i)   // the first place with a floor and room
			{
				const float lift = i < 24 ? 0.02f : i < 48 ? 1.02f : -0.98f;   // on its floor, a step up, a step down
				const float angle = float(turn++) * 2.4f, far = 1.6f + 0.1f * float(i % 24);
				const glm::vec3 there = glm::vec3(seal) + glm::vec3(0.5f + std::sin(angle) * far, lift, 0.5f + std::cos(angle) * far);
				if (room.Overlaps(m_World, there) || !m_World.TraitsAt(BlockAt(there - glm::vec3(0.0f, 1.0f, 0.0f))).Solid || glm::length(there - at) < 1.2f) continue;
				Creature& keeper = m_Creatures->Add(kind, there);
				keeper.Bound = true;
				break;
			}
		}
		m_Warded = seal;
		if (m_Sounds) m_Sounds->Play(Sound::Slam, glm::vec3(seal) + 0.5f, 0.9f, 0.8f);
		Tell("Its guards wake up");
	}

	void GameSession::AnswerBell()
	{
		const CreatureKind* kind = nullptr;
		if (const std::string called = m_Player.TakeCalled(); called == "raid") { if (!CallRaid()) Give({ "tambour", 1 }); }
		else if (!called.empty())
		{
			kind = m_Creatures->Find(called);
			const glm::vec3 ahead = m_Player.Forward();
			Body room;
			room.Width = kind ? kind->Width : 1.0f;
			room.Height = kind ? kind->Height : 1.0f;
			// Ahead, as far as there is room; below ground it does not come out through the roof.
			glm::vec3 at(0.0f);
			const int highest = kind && kind->Highest < float(kWorldHeight) ? 2 : 24;
			for (const float far : { 9.0f, 7.0f, 5.0f, 3.5f })
			{
				at = m_Player.GetBody().Position + glm::normalize(glm::vec3(ahead.x, 0.001f, ahead.z)) * far;
				for (int up = 0; up < highest && room.Overlaps(m_World, at); ++up) at.y += 1.0f;
				if (!room.Overlaps(m_World, at)) break;
			}
			const bool shallow = kind && at.y > kind->Highest;
			if (!kind || kind->Realm != m_Here || shallow || m_Creatures->Great() || room.Overlaps(m_World, at))
			{
				Give({ kind ? kind->Bell : "cloche", 1 });   // not lost for nothing
				Tell(kind && kind->Realm != m_Here ? "Nothing here answers this bell" : shallow ? "It is only heard far below the ground" : m_Creatures->Great() ? "It is already awake" : "There is no room for what sleeps below");
			}
			else m_Creatures->Add(*kind, at + glm::vec3(0.0f, 0.5f, 0.0f));
		}

		kind = nullptr;
		m_Creatures->Great(&kind);
		if (kind && m_Facing.empty()) Tell(kind->Name + " wakes");
		m_Facing = kind ? kind->Name : std::string();
	}

	// "x y z bag|x y z bag|..."; empty ones are not worth writing.
	std::string GameSession::SaveShelves(const Realm& realm)
	{
		std::string text;
		for (const auto& [at, kept] : realm.Shelves)
			if (!kept.IsEmpty()) text += std::to_string(at[0]) + " " + std::to_string(at[1]) + " " + std::to_string(at[2]) + " " + kept.Save() + "|";
		return text;
	}

	Inventory& GameSession::KeptAt(Realm& realm, const glm::ivec3& at)
	{
		Inventory& kept = realm.Shelves[{ at.x, at.y, at.z }];
		kept.Dedicate(m_World.BlockAt(at).GetStation() == Station::Barrel ? Barrels::kBulk : 0);
		return kept;
	}

	void GameSession::LoadShelves(Realm& realm, const std::string& text)
	{
		std::istringstream shelves(text);
		for (std::string shelf; std::getline(shelves, shelf, '|');)
		{
			std::istringstream in(shelf);
			std::array<int, 3> at;
			if (std::string kept; in >> at[0] >> at[1] >> at[2] >> kept) realm.Shelves[at].Load(kept, m_Items);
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
		const float rush = Here().Ropes.Pace() / 26.0f;   // along a rope
		m_Sounds->Around(under ? 0.02f : wind + 0.45f * rush * rush, under ? 0.0f : (rain ? 0.30f * fall * (0.25f + 0.75f * open) : 0.0f) + 0.34f * m_Falling * m_Falling, under ? 1.0f : 0.75f * (1.0f - open));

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
		// Half of what was in the bag stays there; the belt comes along.
		Here().Lost.Leave(m_Firm == glm::vec3(0.0f) ? m_Player.GetBody().Position : m_Firm, m_Player.Bag());
		if (const CreatureKind* great = nullptr; m_Creatures->Great(&great)) m_Creatures->Dismiss(*great);   // it goes back to sleep
		m_Creatures->DismissKeepers();
		m_Warded.reset();
		Dismount();
		m_Player.LetGo();
		if (m_CampRealm != m_Here) Travel(m_CampRealm, m_Camp, false);
		m_Player.GetBody().Position = m_Camp;
		m_Player.GetBody().Velocity = glm::vec3(0.0f);
		m_Player.Health().Wake();
		Morning();
		m_SinceFainted = 0.0f;
	}

	void GameSession::Morning()
	{
		if (m_Day.Night() <= 0.2f) return;
		m_Gone = true;
		if (m_Day.Time > 0.5f) ++m_Day.Day;
		m_Day.Time = 0.30f;
	}

	void GameSession::Sleep()
	{
		m_Camp = m_Player.GetBody().Position;
		m_CampRealm = m_Here;
		if (m_Creatures->Great()) Tell("Not with that thing awake");
		else if (m_Siege.On()) Tell("Not during a raid");
		else if (m_Here != 0) Tell("Night never comes here. You will wake up here if you faint");
		else if (m_Day.Night() <= 0.2f) Tell("It is not dark yet. You will wake up here if you faint");
		else
		{
			Morning();
			m_Player.Health().Feed(30.0f, 60.0f);
			Tell("Good morning");
			if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.4f);
		}
	}

	void GameSession::Bivouac()
	{
		bool watched = false;
		m_Creatures->EachOne([&](Creature& who, const CreatureKind& kind) { watched |= kind.Hostile && who.Alive() && !who.IsFriend() && glm::length(who.GetBody().Position - m_Player.GetBody().Position) < 12.0f; });
		if (m_Creatures->Great()) Tell("Not with that thing awake");
		else if (m_Siege.On()) Tell("Not during a raid");
		else if (m_Here != 0) Tell("Night never comes here");
		else if (m_Day.Night() <= 0.2f) Tell("It is not dark yet");
		else if (m_Player.Flying || !m_Player.GetBody().OnGround()) Tell("Lie down on firm ground");
		else if (watched) Tell("Creatures are too close to sleep");
		else
		{
			Morning();
			m_Player.Health().Feed(15.0f, 30.0f);   // less than in a bed
			Tell("Good morning");
			if (m_Sounds) m_Sounds->PlayHere(Sound::Rise, 0.4f);
		}
	}

	std::string GameSession::NoteAt(const glm::ivec3& at) const
	{
		if (dynamic_cast<const CrafterBlock*>(&m_World.BlockAt(at)))
		{
			const Item* what = Here().Goods.OrderAt(at);
			return what ? "Makes " + what->Name() : "Show it what to make: use it with that in hand";
		}
		if (m_World.BlockAt(at).GetStation() == Station::Stand)
		{
			const auto kept = Here().Shelves.find({ at.x, at.y, at.z });
			return Stands::Told(kept == Here().Shelves.end() ? Inventory() : kept->second);
		}
		if (dynamic_cast<const FishTrapBlock*>(&m_World.BlockAt(at)))
		{
			if (!FishTrapBlock::HasRoom(m_World, at)) return "It wants more water around it";
			const auto kept = Here().Shelves.find({ at.x, at.y, at.z });
			const bool empty = kept == Here().Shelves.end() || kept->second.IsEmpty();
			return empty ? "Nothing in it yet" : "Something is in it";
		}
		if (dynamic_cast<const ScarecrowBlock*>(&m_World.BlockAt(at))) return "Keeps hostile creatures away, " + std::to_string(int(Scarecrows::kReach)) + " blocks around";
		if (dynamic_cast<const DummyBlock*>(&m_World.BlockAt(at))) return m_Practice.Told(at);
		if (m_World.BlockAt(at).GetStation() == Station::Barrel)
		{
			const auto kept = Here().Shelves.find({ at.x, at.y, at.z });
			return Barrels::Told(kept == Here().Shelves.end() ? Inventory() : kept->second);
		}
		const auto note = Here().Notes.find({ at.x, at.y, at.z });
		return note != Here().Notes.end() && m_World.BlockAt(at).GetStation() == Station::Note ? note->second : std::string();
	}

	// "x y z text|...", the text in pairs of figures: anything can be written.
	std::string GameSession::SaveNotes(const Realm::Written& notes)
	{
		static const char figures[] = "0123456789abcdef";
		std::string text;
		for (const auto& [at, note] : notes)
		{
			if (note.empty()) continue;
			text += std::to_string(at[0]) + " " + std::to_string(at[1]) + " " + std::to_string(at[2]) + " ";
			for (const char letter : note) { text += figures[std::uint8_t(letter) >> 4]; text += figures[std::uint8_t(letter) & 15]; }
			text += "|";
		}
		return text;
	}

	void GameSession::LoadNotes(Realm::Written& notes, const std::string& text)
	{
		std::istringstream all(text);
		for (std::string one; std::getline(all, one, '|');)
		{
			std::istringstream in(one);
			std::array<int, 3> at;
			std::string letters, note;
			if (!(in >> at[0] >> at[1] >> at[2] >> letters)) continue;
			const auto figure = [](char c) { return c >= 'a' ? c - 'a' + 10 : c - '0'; };
			for (std::size_t i = 0; i + 1 < letters.size(); i += 2) note += char(figure(letters[i]) * 16 + figure(letters[i + 1]));
			notes[at] = note;
		}
	}

	float GameSession::Room(const glm::vec3& from, const glm::vec3& way, float most) const
	{
		constexpr float kStep = 0.08f, kMargin = 0.22f, kAround = 0.17f;   // the corners of the view are that far from the eye
		const auto blocked = [&](const glm::vec3& at)
		{
			const glm::ivec3 cell = BlockAt(at);
			const BlockTraits& there = m_World.TraitsAt(cell);
			if (!there.Solid) return false;
			const glm::vec3 in = at - glm::vec3(cell);
			for (const CellBox& box : m_World.BoxesAt(cell)) if (glm::all(glm::greaterThan(in, box.Low - 0.05f)) && glm::all(glm::lessThan(in, box.High + 0.05f))) return true;
			return false;
		};
		// Along a floor or a wall, the way itself may stay free while the edge of the view goes in.
		const auto tight = [&](const glm::vec3& at)
		{
			for (int axis = 0; axis < 3; ++axis) for (const float side : { -kAround, kAround })
			{
				glm::vec3 beside = at;
				beside[axis] += side;
				if (blocked(beside)) return true;
			}
			return false;
		};
		float free = 0.0f;
		for (float back = 0.0f; back < most + kMargin; back += kStep)
		{
			if (blocked(from + way * back)) return std::min(free, std::max(0.0f, back - kMargin));
			if (back <= most && !tight(from + way * back)) free = back;
		}
		return free;
	}

	FrameView GameSession::View(float fovY) const
	{
		FrameView view;
		const glm::vec3 looks = m_Look == Look::Front ? -m_Player.Forward() : m_Player.Forward();
		view.Eye = m_Player.Eye();
		if (m_Look != Look::Eyes) view.Eye -= looks * Room(view.Eye, -looks, 3.8f);
		view.Rotation = glm::lookAt(glm::vec3(0.0f), looks, glm::vec3(0.0f, 1.0f, 0.0f));
		const glm::vec2 lean = m_Player.Lean();
		view.Rotation = glm::rotate(glm::mat4(1.0f), lean.x, glm::vec3(0, 0, 1)) * glm::rotate(glm::mat4(1.0f), -lean.y, glm::vec3(1, 0, 0)) * view.Rotation;
		view.FovY = fovY;
		view.ViewDistance = float(m_Streamer->ViewDistance() * kSectionSize);
		view.Time = m_Time;
		view.Underwater = m_World.TraitsAt(BlockAt(view.Eye)).Fluid;
		view.Molten = m_World.TraitsAt(BlockAt(view.Eye)).Hot;
		if (view.Molten) view.WaterSight = m_Player.Helped.Fireproof ? 14.0f : 5.0f;
		else if (m_Player.Helped.Clear) view.WaterSight = 52.0f;
		m_Day.Light(view);
		if (m_Here == 1)   // the dusk of the Upper Fold never ends
		{
			view.SunDirection = glm::normalize(glm::vec3(0.75f, 0.45f, 0.35f));
			view.SunLight = glm::vec3(0.86f, 0.60f, 0.62f) * 0.8f;
			view.SkyLight = glm::vec3(0.40f, 0.36f, 0.56f);
			view.Zenith = glm::vec3(0.10f, 0.06f, 0.22f);
			view.Horizon = glm::vec3(0.72f, 0.42f, 0.50f);
			view.Night = 0.5f;
		}

		if (m_Here == 2)   // no sky: a red haze, and the glow of the walls
		{
			view.SunLight = view.SkyLight = glm::vec3(0.0f);
			view.Zenith = glm::vec3(0.16f, 0.06f, 0.07f);
			view.Horizon = glm::vec3(0.30f, 0.105f, 0.07f);
			view.Night = 0.0f;
			view.Embers = 0.42f;
		}

		Omens::Light(Tonight(), view);
		const BlockHit& target = m_Player.Target();
		view.HasTarget = target.Hit && m_Look != Look::Front;
		view.Target = glm::vec3(target.Block);
		if (target.Hit) view.Outline = &m_Outline.Of(m_World, target.Block);
		if (const ItemStack& held = m_Player.Bag().Held(); target.Hit && !held.Empty())
			if (const auto* wand = dynamic_cast<const BuildingWand*>(held.What))
			{
				m_Planned = BuildingWand::Frame(wand->Plan(m_World, target, m_Player.Bag(), m_Player.GetBody().Low(), m_Player.GetBody().High()), target.Block);
				if (!m_Planned.empty()) view.Outline = &m_Planned;
			}
		view.Breaking = m_Player.BreakProgress();
		m_Creatures->Build(m_World, view.Eye, std::min(view.ViewDistance, 80.0f), view.Bodies);
		m_Volley->Build(view.Bodies);
		Here().Goods.Build(m_World, view.Eye, m_Tiles, m_LineTile, m_Time, view.Bodies);
		Here().Ropes.Build(m_World, view.Eye, m_LineTile, m_PlankTile, view.Bodies);
		Here().Lost.Build(m_World, view.Eye, m_LineTile, m_Time, view.Bodies);
		Here().Vehicles.Build(m_World, view.Eye, m_VehicleTiles, view.Bodies);
		m_Angling.Build(m_World, Hand(), m_LineTile, view.Bodies);
		m_Debris.Build(view.Bodies);
		if (m_Player.Health().Fainted()) {}
		else if (m_Look == Look::Eyes) m_HandView.Build(m_World, m_Player, m_Motion, m_Models, view.Bodies);
		else m_Figure.Build(m_World, m_Player, m_Motion, m_Models, m_Time, view.Bodies);
		Rigging::Build(m_World, m_Player, Hand(), m_LineTile, m_Time, view.Bodies);
		Barrels::Build(m_World, Here().Shelves, view.Eye, m_Models, view.Bodies);
		Stands::Build(m_World, Here().Shelves, view.Eye, m_Time, m_Models, view.Bodies);
		m_Weather->Apply(m_World, view);
		m_Dangers.Build(m_LineTile, view.Bodies);   // last: if there is too much to draw, they go first
		return view;
	}

	std::string GameSession::BiomeName() const
	{
		const glm::ivec3 at = BlockAt(m_Player.GetBody().Position);
		if (const auto site = NearestSite(); site && site->Covers(at.x, at.z, 4)) return site->What->Name();
		return Here().Land->BiomeAt(at.x, at.z).Name;
	}
}
