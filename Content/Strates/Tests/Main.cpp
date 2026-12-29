// The rules of the game, checked without a window: StratesTests returns 0 when all is well.

#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <set>
#include <thread>

#include <Game/Player/Wardrobe.h>
#include <Game/Blocks/HomeBlocks.h>
#include <Game/Session/Barrels.h>
#include <Game/Session/Stands.h>
#include <Game/Session/Scarecrows.h>
#include <Game/Session/LostBags.h>
#include <Game/World/Felling.h>
#include <Game/Blocks/FluidBlock.h>
#include <Game/Blocks/KilnBlocks.h>
#include <Game/Blocks/BlockKinds.h>
#include <Game/Blocks/GameBlocks.h>
#include <Game/Blocks/PaintedBlocks.h>
#include <Game/Blocks/RailBlock.h>
#include <Game/Blocks/SignalBlocks.h>
#include <Game/Blocks/WetBlocks.h>
#include <Game/Items/Repairs.h>
#include <Game/Items/RightTool.h>
#include <Game/Creatures/Population.h>
#include <Game/Generation/Ruins.h>
#include <Game/Items/GameItems.h>
#include <Game/Items/Tempering.h>
#include <Game/Items/Rune.h>
#include <Game/Meshing/Outline.h>
#include <Game/World/WorldStorage.h>
#include <Game/World/SnowCover.h>
#include <Game/Meshing/SectionMesher.h>
#include <Game/Items/BuildingWand.h>
#include <Game/Items/Facts.h>
#include <Game/Progress/Guide.h>
#include <Game/Progress/Reminders.h>
#include <Game/Progress/Tips.h>
#include <Game/Render/Sprites.h>
#include <Game/Session/DangerMarks.h>
#include <Game/Session/GameSession.h>
#include <Game/Session/WorldList.h>

using namespace Strates;

namespace
{
	int g_Failed = 0, g_Checks = 0;
	void Check(bool good, const char* what, int line)
	{
		++g_Checks;
		if (!good) { ++g_Failed; std::printf("  FAILED line %d: %s\n", line, what); }
	}
#define CHECK(condition) Check((condition), #condition, __LINE__)

	class NoRenderer final : public IVoxelRenderer
	{
	public:
		void SetTiles(const TileSet&) override {}
		void SetSection(const glm::ivec3&, const SectionMesh& mesh) override { Vertices += mesh.VertexCount(); ++Uploads; }
		void Clear() override {}
		void SetView(const FrameView&) override {}
		void SetMap(const MapPicture&) override {}
		std::uint32_t AddPicture(const std::vector<Pixel>&, int) override { return 0; }
		VoxelStats Stats() const override { return {}; }
		std::size_t Vertices = 0;
		int Uploads = 0;
	};

	struct Fixture
	{
		TileSet Tiles;
		BlockRegistry Blocks;
		ItemRegistry Items;
		RecipeBook Recipes{ Items };
		Fixture() { RegisterGameBlocks(Blocks); Blocks.Freeze(Tiles); Items.AddBlocks(Blocks); RegisterGameItems(Items); RegisterGameRecipes(Recipes); }
	};

	double Milliseconds(const std::function<void()>& work)
	{
		const auto start = std::chrono::steady_clock::now();
		work();
		return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
	}

	// A flat floor at y = 9 (feet at 10) over 3 x 3 columns, lit.
	void Flatland(World& world, const Fixture& f)
	{
		for (int z = -1; z <= 1; ++z)
			for (int x = -1; x <= 1; ++x)
			{
				ColumnBuilder builder({ x, z });
				for (int y = 0; y < 10; ++y) for (int k = 0; k < kSectionSize * kSectionSize; ++k) builder.Set(k % kSectionSize, y, k / kSectionSize, f.Blocks.Find("schiste"));
				Column& column = world.Add({ x, z });
				column.Data = builder.Finish();
				column.Generated = true;
			}
	}

	std::uint8_t LightAt(const std::array<std::shared_ptr<const SectionLight>, kSectionsHigh>& light, int x, int y, int z)
	{
		return (*light[std::size_t(y >> kSectionBits)])[std::size_t(CellIndex(x, y & kSectionMask, z))];
	}

	void TestTiles(const Fixture& f)
	{
		CHECK(f.Tiles.Count() > 25);
		const auto levels = f.Tiles.BuildAtlas();
		CHECK(levels.size() == kTileLevels && levels.back().size() == std::size_t(kTilesPerRow * kTilesPerRow));
	}

	void TestGenerator(const Fixture& f)
	{
		const TerraceGenerator a(f.Blocks, 42), b(f.Blocks, 42), other(f.Blocks, 43);
		const ColumnData first = a.Generate({ 3, -7 }), again = b.Generate({ 3, -7 });
		bool same = true, differs = false;
		const ColumnData elsewhere = other.Generate({ 3, -7 });
		for (std::size_t s = 0; s < kSectionsHigh; ++s)
		{
			same &= first.Blocks[s]->Ids == again.Blocks[s]->Ids;
			differs |= first.Blocks[s]->Ids != elsewhere.Blocks[s]->Ids;
		}
		CHECK(same);
		CHECK(differs);
		const glm::vec3 spawn = a.SpawnPoint();
		CHECK(spawn.y > float(kSeaLevel));
	}

	void TestLight(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		// A roof of 21 x 21 at y = 14 and a lantern far from it.
		for (int z = 5; z < 26; ++z) for (int x = 5; x < 26; ++x) world.SetBlock({ x, 14, z }, f.Blocks.Find("planches"));
		world.SetBlock({ 15, 10, 15 }, f.Blocks.Find("lampion"));
		ColumnNeighbourhood around;
		CHECK(world.Neighbourhood({ 0, 0 }, &Column::Generated, around));
		const auto light = BuildLight(around, f.Blocks.TraitsTable());
		CHECK(LightAt(light, 1, 10, 1) >> 4 == kMaxLight);          // open sky
		CHECK(LightAt(light, 4, 10, 15) >> 4 == kMaxLight);
		CHECK(LightAt(light, 5, 10, 15) >> 4 == kMaxLight - 1);     // one step under the roof
		CHECK(LightAt(light, 8, 10, 15) >> 4 == kMaxLight - 4);
		CHECK((LightAt(light, 15, 10, 15) & 15) == 14);             // the lantern
		CHECK((LightAt(light, 18, 10, 15) & 15) == 11);
		CHECK(LightAt(light, 15, 5, 15) == 0);                      // inside the rock
	}

	void TestMesh(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		ColumnNeighbourhood around;
		world.Neighbourhood({ 0, 0 }, &Column::Generated, around);
		SectionMesh mesh = BuildSectionMesh(around, 0, f.Blocks);
		CHECK(mesh.Of(RenderPass::Opaque).size() == 32u * 32u * 4u);   // only the top of the floor
		world.SetBlock({ 10, 20, 10 }, f.Blocks.Find("ocrelle"));
		world.Neighbourhood({ 0, 0 }, &Column::Generated, around);
		mesh = BuildSectionMesh(around, 0, f.Blocks);
		CHECK(mesh.Of(RenderPass::Opaque).size() == (32u * 32u + 6u) * 4u);

		// Grass has the colour of its country on the top and on the sides; the soil under it keeps its own.
		const std::uint16_t dry = PackColor(0.95f, 0.70f, 0.30f);
		for (const char* cover : { "tapis", "mue" })
		{
			ColumnBuilder country({ 0, 0 });
			country.Tint().fill(dry);
			World meadow(f.Blocks);
			Flatland(meadow, f);
			meadow.SetBlock({ 10, 20, 10 }, f.Blocks.Find(cover));
			meadow.Neighbourhood({ 0, 0 }, &Column::Generated, around);
			around[4].Tint = country.Finish().Tint;
			int dressed = 0, white = 0;
			mesh = BuildSectionMesh(around, 0, f.Blocks);
			for (const VoxelVertex& corner : mesh.Of(RenderPass::Opaque)) if ((corner.Place >> 10 & 1023) >= 20 * 16) (corner.Light >> 16 == dry ? dressed : white) += 1;
			CHECK(dressed == 20 && white == 4);   // all but what is under it
			const TilePixels& side = f.Tiles.Pixels(f.Blocks.Get(f.Blocks.Find(cover)).FaceTile(int(Face::East), 0));
			int covered = 0, bare = 0;
			for (const Pixel& pixel : side) (pixel.A == 255 ? covered : bare) += 1;
			CHECK(covered > 150 && bare > 400);
			CHECK(side[0].A == 255 && side[(kTileSize - 1) * kTileSize].A == 250);
		}
	}

	void TestWorldRules(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		int broken = 0;
		world.OnBroken = [&](const BrokenBlock&, const Block&) { ++broken; };
		const BlockId plant = f.Blocks.Find("clochelume");
		CHECK(world.SetBlock({ 4, 10, 4 }, plant));
		world.Break({ 4, 9, 4 });                                    // the plant loses its ground
		CHECK(world.GetBlock({ 4, 10, 4 }) == kAir);
		CHECK(broken == 2);
		CHECK(!world.SetBlock({ 4000, 10, 4 }, plant));              // not loaded
		CHECK(!world.SetBlock({ 4, kWorldHeight, 4 }, plant));

		const BlockHit hit = CastBlockRay(world, { 8.5f, 13.0f, 8.5f }, { 0, -1, 0 }, 5.0f);
		CHECK(hit.Hit && hit.Block == glm::ivec3(8, 9, 8) && hit.Side == Face::Up);
		CHECK(std::abs(hit.Distance - 3.0f) < 0.001f);
		CHECK(!CastBlockRay(world, { 8.5f, 18.0f, 8.5f }, { 0, -1, 0 }, 5.0f).Hit);
	}

	void TestPlayer(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		world.OnBroken = [&](const BrokenBlock&, const Block& block) { player.Bag().Add(*f.Items.Find(block.GetDrop().Item), 1); };
		player.GetBody().Position = { 8.5f, 14.0f, 8.5f };
		PlayerIntent still;
		for (int i = 0; i < 120; ++i) player.Update(world, still, 1.0f / 60.0f);
		CHECK(player.GetBody().OnGround());
		CHECK(std::abs(player.GetBody().Position.y - 10.0f) < 0.01f);

		// A wall two blocks high stops it, a jump gets it over one.
		for (int x = 0; x < 20; ++x) { world.SetBlock({ x, 10, 4 }, f.Blocks.Find("ocrelle")); world.SetBlock({ x, 11, 4 }, f.Blocks.Find("ocrelle")); }
		PlayerIntent ahead;
		ahead.Walk = { 0, 1 };
		for (int i = 0; i < 180; ++i) player.Update(world, ahead, 1.0f / 60.0f);
		CHECK(player.GetBody().Position.z > 5.29f && player.GetBody().Position.z < 5.35f);
		for (int x = 0; x < 20; ++x) world.SetBlock({ x, 11, 4 }, kAir);
		ahead.Jump = true;
		for (int i = 0; i < 120; ++i) player.Update(world, ahead, 1.0f / 60.0f);
		CHECK(player.GetBody().Position.z < 4.0f);

		// Mines the ground, then builds it back.
		PlayerIntent mine;
		player.Pitch = -1.5f;
		for (int i = 0; i < 30; ++i) player.Update(world, still, 1.0f / 60.0f);
		mine.Break = true;
		int frames = 0;
		while (player.Bag().Held().Empty() && ++frames < 300) player.Update(world, mine, 1.0f / 60.0f);
		CHECK(frames > 80 && frames < 115);   // schist: 1.6 s by hand
		CHECK(player.Bag().CountOf(*f.Items.Find("schiste")) == 1);
	}

	void TestInventory(const Fixture& f)
	{
		Inventory bag;
		const Item& stone = *f.Items.Find("schiste");
		CHECK(bag.Add(stone, 120) == 0);
		CHECK(bag.At(0).Count == 50 && bag.At(2).Count == 20);
		bag.Swap(0, 9);
		bag.Swap(2, 1);
		CHECK(bag.At(0).Empty() && bag.At(9).Count == 50 && bag.At(1).Count == 50 && bag.At(2).Count == 20);
		CHECK(bag.Add(stone, 100000) > 0);
		Inventory copy;
		copy.Load(bag.Save(), f.Items);
		CHECK(copy.Save() == bag.Save());
	}

	void TestRecipes(const Fixture& f)
	{
		const auto count = [&](const Inventory& bag, const char* key) { return bag.CountOf(*f.Items.Find(key)); };
		const auto make = [&](Inventory& bag, Station where, const char* key)
		{
			for (const Recipe* recipe : f.Recipes.At(where)) if (recipe->Result == f.Items.Find(key) && RecipeBook::Make(*recipe, bag)) return true;
			return false;
		};
		// From bare hands to the best tool, only with what the world gives.
		Inventory bag;
		for (const auto& [key, number] : { std::pair("lamellier", 6), std::pair("schiste", 12), std::pair("ocrelle", 3), std::pair("bleuargile", 4) }) bag.Add(*f.Items.Find(key), number);
		CHECK(!make(bag, Station::Hand, "presse"));
		CHECK(make(bag, Station::Hand, "planches") && make(bag, Station::Hand, "planches") && make(bag, Station::Hand, "planches"));
		CHECK(count(bag, "planches") == 9 && count(bag, "lamellier") == 3);
		CHECK(make(bag, Station::Hand, "presse"));   // planks are in two of its layers
		CHECK(count(bag, "planches") == 4 && count(bag, "schiste") == 10);
		CHECK(make(bag, Station::Hand, "hampe") && make(bag, Station::Press, "hampe"));   // hand recipes work anywhere
		CHECK(!make(bag, Station::Hand, "burin_ocrelle"));
		CHECK(make(bag, Station::Press, "burin_ocrelle"));
		CHECK(make(bag, Station::Press, "foyer") && !make(bag, Station::Press, "plaque_ferrane"));
		bag.Add(*f.Items.Find("eclat_ferrane"), 6); bag.Add(*f.Items.Find("eclat_braisite"), 9); bag.Add(*f.Items.Find("eclat_verdine"), 6);
		for (int i = 0; i < 3; ++i) CHECK(make(bag, Station::Hearth, "plaque_ferrane") && make(bag, Station::Hearth, "plaque_verdine"));
		CHECK(make(bag, Station::Press, "burin_verdine"));
		CHECK(count(bag, "eclat_braisite") == 0 && count(bag, "plaque_ferrane") == 0);

		// A full bag keeps its layers.
		Inventory full;
		full.Add(*f.Items.Find("lamellier"), Inventory::kSlots * 50);
		CHECK(!make(full, Station::Hand, "planches"));
		CHECK(count(full, "lamellier") == Inventory::kSlots * 50);

		// Whatever a recipe or a block needs or leaves exists, and every item has a picture.
		for (std::size_t id = 1; id < f.Blocks.Count(); ++id)
		{
			const Drop drop = f.Blocks.Get(BlockId(id)).GetDrop();
			CHECK(drop.Item.empty() || f.Items.Find(drop.Item) || f.Blocks.Get(BlockId(id)).Hardness() < 0.0f);
		}
		for (std::size_t id = 0; id < f.Items.Count(); ++id)
		{
			int painted = 0;
			for (const Pixel& pixel : f.Items.Get(ItemId(id)).Picture(f.Tiles, 64)) painted += pixel.A > 0;
			CHECK(painted > 100);
		}
		for (const std::string_view drawing : Sprites::All())
		{
			// Its shadow: the same shape, never as strong as the thing.
			const std::vector<Pixel> thing = Sprites::Draw(drawing, glm::vec3(0.8f), Sprites::kGrid), shadow = Sprites::Shadow(drawing, Sprites::kGrid);
			bool same = thing.size() == shadow.size();
			for (std::size_t i = 0; same && i < thing.size(); ++i) same = (thing[i].A > 0) == (shadow[i].A > 0) && shadow[i].A < 200;
			CHECK(same);
			int seen = 0, line = 0;
			bool edge = true;
			// White is the hardest: the line takes a little of what it goes around.
			for (const Pixel& pixel : Sprites::Draw(drawing, glm::vec3(1.0f), Sprites::kGrid)) { seen += pixel.A > 0; line += pixel.A > 0 && int(pixel.R) + pixel.G + pixel.B < 115; }
			CHECK(seen > 40);
			const std::vector<Pixel> whole = Sprites::Draw(drawing, glm::vec3(1.0f), Sprites::kGrid);
			for (int y = 0; y < Sprites::kGrid; ++y)
				for (int x = 0; x < Sprites::kGrid; ++x)
					if (const Pixel& pixel = whole[std::size_t(y * Sprites::kGrid + x)]; pixel.A > 0 && (x == 0 || y == 0 || x == Sprites::kGrid - 1 || y == Sprites::kGrid - 1)) edge &= int(pixel.R) + pixel.G + pixel.B < 115;
			CHECK(edge);
			CHECK(line > 15 && line < seen);          // the hand leaves the line out, and only the line
		}
	}

	void TestTools(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		int broken = 0;
		world.OnBroken = [&](const BrokenBlock&, const Block&) { ++broken; };
		player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		player.Pitch = -1.5f;
		PlayerIntent mine;
		mine.Break = true;
		const auto breakOne = [&](const char* block)
		{
			world.SetBlock({ 8, 9, 8 }, f.Blocks.Find(block));
			player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
			int frames = 0;
			while (world.GetBlock({ 8, 9, 8 }) != kAir && ++frames < 1000) player.Update(world, mine, 1.0f / 60.0f);
			return frames;
		};
		const int byHand = breakOne("ferrane");
		CHECK(broken == 0);                       // too hard for the hand: nothing left
		player.Bag().Add(*f.Items.Find("burin_ocrelle"), 1);
		const int byTool = breakOne("ferrane");
		CHECK(broken == 1 && byTool * 2 < byHand);
		breakOne("verdine");
		CHECK(broken == 1);                       // needs a better one
		CHECK(player.Bag().Held().Wear == 2);
		Inventory copy;
		copy.Load(player.Bag().Save(), f.Items);
		CHECK(copy.At(0).Wear == 2);
		for (int i = 2; i < player.Bag().Held().What->Lifetime() - 1; ++i) player.Bag().WearOut(0);
		CHECK(!player.Bag().Held().Empty() && player.Bag().WearOut(0) && player.Bag().Held().Empty());

		// The use button opens a station once, whatever is held.
		world.SetBlock({ 8, 9, 8 }, f.Blocks.Find("presse"));
		player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		player.Bag().Add(*f.Items.Find("schiste"), 5);
		PlayerIntent use;
		use.Use = true;
		player.Update(world, use, 1.0f / 60.0f);
		CHECK(player.TakeOpened() == Station::Press);
		for (int i = 0; i < 40; ++i) player.Update(world, use, 1.0f / 60.0f);
		CHECK(player.TakeOpened() == Station::Hand && player.Bag().Held().Count == 5);
	}

	void TestVitals(const Fixture& f)
	{
		Vitals vitals;
		Surroundings night;
		night.Night = 1.0f;
		for (int i = 0; i < 300 * 10; ++i) vitals.Update(night, 0.1f);
		CHECK(vitals.Warmth() > 20.0f && vitals.Warmth() < 60.0f);   // five minutes outside at night
		Surroundings lamp = night;
		lamp.Lamp = 0.9f;
		CHECK(Vitals::WarmthRate(lamp) > 0.0f);
		for (int i = 0; i < 400 * 10; ++i) vitals.Update(night, 0.1f);
		CHECK(vitals.Warmth() == 0.0f && vitals.Vigour() < 100.0f);

		Vitals diver;
		Surroundings deep;
		deep.InWater = deep.HeadInWater = true;
		for (int i = 0; i < 100; ++i) diver.Update(deep, 0.1f);
		CHECK(diver.Breath() > 0.0f && diver.Vigour() == 100.0f);
		for (int i = 0; i < 300; ++i) diver.Update(deep, 0.1f);
		CHECK(diver.Fainted());

		// Falling: three blocks do nothing, twelve hurt.
		World world(f.Blocks);
		Flatland(world, f);
		for (const auto& [height, hurts] : { std::pair(3.0f, false), std::pair(12.0f, true) })
		{
			Player player;
			player.GetBody().Position = { 8.5f, 10.0f + height, 8.5f };
			for (int i = 0; i < 180; ++i) player.Update(world, {}, 1.0f / 60.0f);
			CHECK(player.GetBody().OnGround() && (player.Health().Vigour() < 100.0f) == hurts);
		}

		// Food is eaten only when it is of use.
		Player eater;
		eater.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		eater.Bag().Add(*f.Items.Find("feuillete"), 2);
		PlayerIntent eat;
		eat.Use = true;
		eater.Update(world, eat, 1.0f / 60.0f);
		CHECK(eater.Bag().Held().Count == 2);
		eater.Health().Chill(60.0f);
		eater.Update(world, {}, 1.0f / 60.0f);
		eater.Update(world, eat, 1.0f / 60.0f);
		CHECK(eater.Bag().Held().Count == 1 && eater.Health().Warmth() == 80.0f);
	}

	void LightAll(World& world, const Fixture& f)
	{
		ColumnNeighbourhood around;
		if (world.Neighbourhood({ 0, 0 }, &Column::Generated, around)) world.Find({ 0, 0 })->Data.Light = BuildLight(around, f.Blocks.TraitsTable());
	}

	void TestCreatures(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		LightAll(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 5);
		population.Appearing = false;
		int left = 0;
		population.OnFell = [&](const Drop& drop) { left += drop.Count; CHECK(f.Items.Find(drop.Item)); };
		Vitals prey;
		const glm::vec3 player(16.5f, 10.0f, 16.5f);
		const auto live = [&](float seconds, float night) { for (int i = 0; i < int(seconds * 60.0f); ++i) population.Update(world, player, &prey, night, 1.0f / 60.0f); };

		// A grazer is struck: it runs, and leaves something when it falls.
		Creature& grazer = population.Add(*population.Find("feuilletin"), { 16.5f, 10.0f, 18.5f });
		CHECK(population.Aimed(player + glm::vec3(0, 0.4f, 0), { 0, 0, 1 }, 4.0f) == &grazer);
		CHECK(!population.Aimed(player + glm::vec3(0, 0.4f, 0), { 0, 0, -1 }, 4.0f));
		CHECK(!population.Strike(grazer, 4.0f, player));
		live(2.0f, 0.0f);
		CHECK(glm::length(grazer.GetBody().Position - player) > 4.0f);
		CHECK(population.Strike(grazer, 40.0f, player) && left > 0);
		live(0.1f, 0.0f);
		CHECK(population.CountOf(*population.Find("feuilletin")) == 0);

		// A grisou comes in the night and takes warmth, not vigour.
		population.Add(*population.Find("grisou"), { 16.5f, 10.0f, 24.5f });
		live(5.0f, 1.0f);
		CHECK(prey.Warmth() < 95.0f && prey.Vigour() == 100.0f);
		// A lamp keeps it away.
		world.SetBlock({ 16, 10, 16 }, f.Blocks.Find("lampion"));
		LightAll(world, f);
		live(4.0f, 1.0f);
		const float warmth = prey.Warmth();
		live(3.0f, 1.0f);
		CHECK(prey.Warmth() == warmth);
		// The morning ends it, and it leaves nothing.
		const int before = left;
		live(12.0f, 0.0f);
		CHECK(population.CountOf(*population.Find("grisou")) == 0 && left == before);

		// By day, grazers come by themselves, never too many nor too near.
		population.Appearing = true;
		static const std::string meadow = "Aigue Meadow";
		population.CountryAt = [](int, int) -> const std::string& { return meadow; };
		for (auto& [at, column] : world.Columns()) column.Data.Light = world.Find({ 0, 0 })->Data.Light;
		live(60.0f, 0.0f);
		CHECK(population.CountOf(*population.Find("feuilletin")) > 0 && population.CountOf(*population.Find("feuilletin")) <= population.Find("feuilletin")->Most);
		CHECK(population.CountOf(*population.Find("grisou")) == 0 && population.CountOf(*population.Find("arpenteur")) == 0);

		// Each kind has a body, within reason.
		for (const char* key : { "feuilletin", "arpenteur", "lucine", "grisou" })
		{
			std::vector<BodyPart> parts;
			population.Find(key)->Make()->Build(parts);
			CHECK(parts.size() >= 5 && parts.size() <= 24);
		}
	}

	void TestCallings()
	{
		Callings learnt;
		int rises = 0;
		learnt.OnRise = [&](Calling, int) { ++rises; };
		CHECK(learnt.Rank(Calling::Delver) == 0 && learnt.DigSpeed() == 1.0f);
		for (int i = 0; i < 100; ++i) learnt.Learn(Calling::Delver, 1.0f);
		CHECK(learnt.Rank(Calling::Delver) == 2 && rises == 2 && learnt.DigSpeed() > 1.0f);
		learnt.Visit({ 5, 40, 5 });
		learnt.Visit({ 60, 40, 9 });    // the same place
		learnt.Visit({ -5, 40, 5 });
		CHECK(std::abs(learnt.Progress(Calling::Wanderer) - 0.5f) < 0.01f);
		Callings copy;
		copy.Load(learnt.Save());
		copy.Visit({ 5, 40, 5 });
		CHECK(copy.Save() == learnt.Save());
		learnt.Learn(Calling::Keeper, 1e6f);
		CHECK(learnt.Rank(Calling::Keeper) == Callings::kHighest && learnt.Progress(Calling::Keeper) == 1.0f);
	}

	void TestVaults(const Fixture& f)
	{
		// Somewhere within a few minutes' walk there is a vault, whole, with a cache on its floor.
		const TerraceGenerator generator(f.Blocks, 42);
		const BlockId cache = f.Blocks.Find("cache"), stone = f.Blocks.Find("nuitee");
		int caches = 0, standing = 0, clear = 0;   // the great ruins have some too, on other floors
		for (int z = -6; z < 6; ++z)
			for (int x = -6; x < 6; ++x)
			{
				const ColumnData column = generator.Generate({ x, z });
				for (int y = 1; y < kWorldHeight; ++y)
					for (int k = 0; k < kSectionSize * kSectionSize; ++k)
					{
						const auto at = [&](int h) { return column.Blocks[std::size_t(h >> kSectionBits)]->Ids[std::size_t(CellIndex(k % kSectionSize, h & kSectionMask, k / kSectionSize))]; };
						if (at(y) != cache) continue;
						++caches;
						standing += at(y - 1) == stone && at(y + 1) == kAir;
						clear += at(y - 1) != kAir && (at(y + 1) == kAir || f.Blocks.Traits(at(y + 1)).Fluid);   // or in a wreck
					}
			}
		std::printf("caches in 384 x 384 blocks: %d\n", caches);
		CHECK(standing > 3 && caches < 130 && clear == caches);

		Random dice(3);
		const World empty(f.Blocks);
		for (int i = 0; i < 40; ++i)
		{
			const auto finds = f.Blocks.Get(cache).Leaves({ empty, glm::ivec3(0) }, dice);
			CHECK(finds.size() == 3 && finds[0].Item == "echo");
			for (const Drop& find : finds) if (!f.Items.Find(find.Item)) CHECK(false);
		}
	}

	void TestMantlesAndBoss(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		player.Bag().Add(*f.Items.Find("manteau_feuillet"), 1);
		player.Bag().Add(*f.Items.Find("manteau_ferrane"), 1);
		player.Bag().Add(*f.Items.Find("cloche"), 1);
		PlayerIntent use;
		use.Use = true;
		const auto useSlot = [&](int slot) { player.Bag().Select(slot); player.Update(world, {}, 1.0f / 60.0f); player.Update(world, use, 1.0f / 60.0f); };
		useSlot(0);
		CHECK(player.Worn.What == f.Items.Find("manteau_feuillet") && player.Bag().CountOf(*f.Items.Find("manteau_feuillet")) == 0);
		useSlot(1);
		CHECK(player.Worn.What == f.Items.Find("manteau_ferrane") && player.Bag().CountOf(*f.Items.Find("manteau_feuillet")) == 1);
		useSlot(2);
		CHECK(player.TakeCalled() == "morterrain" && player.TakeCalled().empty() && player.Bag().CountOf(*f.Items.Find("cloche")) == 0);
		Vitals bare, clad;
		clad.Warding = 0.5f;
		bare.Hurt(20.0f);
		clad.Hurt(20.0f);
		CHECK(bare.Vigour() == 80.0f && clad.Vigour() == 90.0f);

		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		Drop left;
		population.OnFell = [&](const Drop& drop) { left = drop; };
		Vitals prey;
		CHECK(!population.Great());
		Creature& boss = population.Add(*population.Find("morterrain"), { 16.5f, 10.5f, 24.5f });
		CHECK(population.Great() == &boss && boss.Greatness() == 1.0f);
		population.Strike(boss, 10.0f, {});                       // closed: hardly felt
		const float closed = 1.0f - boss.Greatness();
		CHECK(closed > 0.0f && closed < 0.02f);
		float most = 0.0f;
		const glm::vec3 stand(16.5f, 10.0f, 16.5f);
		bool fell = false;
		for (int i = 0; i < 60 * 120 && !fell; ++i)               // struck as a player would, every half second
		{
			population.Update(world, stand, &prey, 1.0f, 1.0f / 60.0f);
			if (i % 30) continue;
			const float before = boss.Greatness();
			fell = population.Strike(boss, 8.0f, stand);
			if (!fell) most = std::max(most, before - boss.Greatness());
		}
		CHECK(most > closed * 3.0f);                              // open: felt
		CHECK(fell && left.Item == "coeur_strate" && left.Count >= 5);
		CHECK(prey.Vigour() < 100.0f);
		CHECK(population.CountOf(*population.Find("grisou")) >= 2);
	}

	// A tree cut at its foot comes down whole, with its own leaves; what is built stays.
	void TestFelling(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		for (auto& [at, column] : world.Columns()) { column.Lit = true; column.Data.Light.fill(UniformLight(true)); }
		const auto id = [&](const char* key) { return f.Blocks.Find(key); };
		const auto count = [&](const char* key) { int n = 0; for (int y = 10; y < 60; ++y) for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) n += world.GetBlock({ x, y, z }) == id(key); return n; };
		const auto clear = [&] { for (int y = 10; y < 60; ++y) for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) if (world.GetBlock({ x, y, z }) != kAir) world.SetBlock({ x, y, z }, kAir); };
		const Item& food = *f.Items.Find("engrais");
		const auto grow = [&](const char* sapling, const glm::ivec3& at)
		{
			world.SetBlock(at - glm::ivec3(0, 1, 0), id("terreau"));
			world.SetBlock(at, id(sapling));
			BlockHit target; target.Hit = true; target.Block = at; target.Side = Face::Up;
			for (int i = 0; i < 40 && world.GetBlock(at) == id(sapling); ++i) { UseContext context{ world, target, glm::vec3(0.0f), glm::vec3(0.0f) }; food.Use(context); }
		};
		const auto cut = [&](const glm::ivec3& at) { const BlockId trunk = world.GetBlock(at); world.SetBlock(at, kAir); return Felling::Of(world, at, trunk); };
		const auto fell = [&](const Felling& tree) { for (const glm::ivec3& at : tree.Trunk) world.SetBlock(at, kAir); for (const glm::ivec3& at : tree.Crown) world.SetBlock(at, kAir); };
		struct Kind { const char* Sapling; const char* Trunk; const char* Crown; };
		for (const Kind& kind : { Kind{ "pousse", "lamellier", "lamelles" }, Kind{ "pousse_flute", "flutier", "bulbe" }, Kind{ "pousse_ombelle", "ombelle_pied", "ombelle" } })
		{
			clear();
			grow(kind.Sapling, { 16, 10, 16 });
			const int trunks = count(kind.Trunk), crown = count(kind.Crown);
			CHECK(trunks > 1 && crown > 0);
			const auto tree = cut({ 16, 10, 16 });
			CHECK(tree && int(tree->Trunk.size()) == trunks - 1);
			if (!tree) continue;
			fell(*tree);
			std::printf("%s cut: %d logs, %d of its top, %d left\n", kind.Trunk, trunks, crown, count(kind.Crown));
			CHECK(count(kind.Trunk) == 0 && count(kind.Crown) * 10 <= crown);
		}
		// Two trees side by side: the other one keeps its trunk and most of its leaves.
		clear();
		grow("pousse", { 14, 10, 16 });
		const int alone = count("lamelles"), logs = count("lamellier");
		grow("pousse", { 20, 10, 16 });
		const int both = count("lamellier");
		CHECK(both > logs);
		if (const auto tree = cut({ 14, 10, 16 }); tree) { fell(*tree); CHECK(count("lamellier") == both - logs && count("lamelles") * 3 > alone); }
		else CHECK(false);
		// A post is no tree, nor a trunk that holds a house.
		clear();
		for (int y = 10; y < 16; ++y) world.SetBlock({ 16, y, 16 }, id("lamellier"));
		CHECK(!cut({ 16, 10, 16 }));
		clear();
		grow("pousse", { 16, 10, 16 });
		world.SetBlock({ 17, 11, 16 }, id("planches"));
		CHECK(!cut({ 16, 10, 16 }));
		CHECK(!Felling::Of(world, { 5, 9, 5 }, id("schiste")));
	}

	// What is lost by fainting waits there, whole, even through a save.
	void TestLostBags(const Fixture& f)
	{
		const Item &planks = *f.Items.Find("planches"), &stone = *f.Items.Find("schiste"), &axe = *f.Items.Find("serpe_bois");
		Inventory bag;
		LostBags lost;
		CHECK(!lost.Leave(glm::vec3(5.0f), bag) && lost.All().empty());
		bag.Add(planks, 20);                                           // on the belt
		bag.Swap(0, 12);
		bag.Add(axe, 1);
		bag.Swap(0, 13);
		bag.Add(stone, 9);
		CHECK(lost.Leave({ 5.5f, 10.0f, 5.5f }, bag) && lost.All().size() == 1);
		CHECK(bag.CountOf(planks) == 10 && bag.CountOf(axe) == 1 && bag.CountOf(stone) == 9);
		LostBags again;
		again.Load(lost.Save(), f.Items);
		CHECK(again.All().size() == 1 && again.Save() == lost.Save());
		CHECK(again.Collect({ 9.0f, 10.0f, 5.5f }, bag) == LostBags::Found::Nothing);
		// No room: it waits; some room: some of it.
		Inventory full;
		full.Add(stone, stone.MaxStack() * Inventory::kSlots);
		CHECK(again.Collect({ 5.5f, 10.0f, 5.5f }, full) == LostBags::Found::Nothing && again.All().size() == 1);
		CHECK(again.Collect({ 5.9f, 10.0f, 5.5f }, bag) == LostBags::Found::All && again.All().empty() && bag.CountOf(planks) == 20);
		for (std::size_t i = 0; i < LostBags::kMost + 2; ++i) { bag.Add(planks, 64); CHECK(lost.Leave(glm::vec3(float(i) * 9.0f), bag)); }
		CHECK(lost.All().size() == LostBags::kMost);
	}

	// Crouching: slower, lower, and never over an edge, but down a low step.
	void TestCrouch(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId rock = f.Blocks.Find("schiste");
		for (int y = 10; y < 13; ++y) for (int z = 14; z < 19; ++z) for (int x = 14; x < 19; ++x) world.SetBlock({ x, y, z }, rock);
		const float dt = 1.0f / 60.0f;
		PlayerIntent go;
		go.Walk.y = 1.0f;
		const auto walk = [&](float yaw, bool low, int frames)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 13.0f, 16.5f };
			player.Yaw = yaw;
			for (int i = 0; i < 20; ++i) { PlayerIntent still; still.Dive = low; player.Update(world, still, dt); }
			PlayerIntent intent = go;
			intent.Dive = low;
			intent.Run = true;
			for (int i = 0; i < frames; ++i) player.Update(world, intent, dt);
			return player;
		};
		for (const float yaw : { 0.0f, 0.8f, 1.5707963f, 2.6f, -2.0f })
		{
			CHECK(walk(yaw, false, 240).GetBody().Position.y < 10.1f);     // over it goes
			const Player careful = walk(yaw, true, 600);
			const glm::vec3 at = careful.GetBody().Position;
			CHECK(std::abs(at.y - 13.0f) < 0.01f && std::max(std::abs(at.x - 16.5f), std::abs(at.z - 16.5f)) > 2.3f);   // up to the edge
			CHECK(careful.Crouching() > 0.95f && careful.Eye().y - at.y < Player::kEyeHeight - 0.25f);
		}
		CHECK(glm::length(walk(0.0f, true, 30).GetBody().Position - glm::vec3(16.5f, 13.0f, 16.5f)) < 0.5f * glm::length(walk(0.0f, false, 30).GetBody().Position - glm::vec3(16.5f, 13.0f, 16.5f)));
		// Wherever it looks, at any pace, with frames of any length, and turning on the edge.
		int fell = 0;
		Random dice(5);
		for (int run = 0; run < 60; ++run)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 13.0f, 16.5f };
			player.Yaw = dice.Unit() * 6.28f;
			player.Pace = 1.0f + dice.Unit();
			for (int i = 0; i < 20; ++i) { PlayerIntent still; still.Dive = true; player.Update(world, still, dt); }
			for (int i = 0; i < 900; ++i)
			{
				PlayerIntent intent = go;
				intent.Dive = true;
				if (i > 300) intent.Walk = { float(i / 40 % 3) - 1.0f, float(i / 70 % 3) - 1.0f };
				intent.Turn.x = i > 300 ? 0.02f : 0.0f;
				player.Update(world, intent, run % 2 && i % 5 == 0 ? 0.0023f : dt * (0.5f + dice.Unit()));   // some frames are very short
			}
			fell += player.GetBody().Position.y < 12.9f;
		}
		CHECK(fell == 0);
		std::printf("crouching along edges: %d of 60 fell\n", fell);
		// Up again; and in the air it holds nothing.
		Player player = walk(0.0f, true, 600);
		for (int i = 0; i < 60; ++i) player.Update(world, {}, dt);
		CHECK(player.Crouching() < 0.05f);
		int off = 0;
		for (int i = 0; i < 300; ++i) { player.Update(world, {}, 0.0015f + 0.00001f * float(i)); off += !player.GetBody().OnGround(); }
		CHECK(off == 0);                                                     // it stands, however short the frames
	}

	void TestGrowth(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		for (auto& [at, column] : world.Columns()) { column.Lit = true; column.Data.Light.fill(UniformLight(true)); }
		const auto id = [&](const char* key) { return f.Blocks.Find(key); };
		const auto count = [&](const char* key) { int n = 0; for (int y = 10; y < 40; ++y) for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) n += world.GetBlock({ x, y, z }) == id(key); return n; };
		const Item& food = *f.Items.Find("engrais");
		const auto feed = [&](const glm::ivec3& at) { BlockHit target; target.Hit = true; target.Block = at; target.Side = Face::Up; UseContext context{ world, target, glm::vec3(0.0f), glm::vec3(0.0f) }; const bool spent = food.Use(context); return std::pair(spent, context.Told); };
		const glm::ivec3 foot(16, 10, 16);
		CHECK(!f.Blocks.Get(id("pousse")).CanStay(world, foot));       // not on rock
		// Each kind becomes its own tree, whole across columns.
		struct Young { const char* Key; const char* Stem; const char* Top; };
		for (const Young& young : { Young{ "pousse", "lamellier", "lamelles" }, Young{ "pousse_flute", "flutier", "bulbe" }, Young{ "pousse_ombelle", "ombelle_pied", "ombelle" } })
		{
			world.SetBlock(foot - glm::ivec3(0, 1, 0), id("tapis"));
			CHECK(f.Blocks.Get(id(young.Key)).CanStay(world, foot));
			world.SetBlock(foot, id(young.Key));
			CHECK(feed(foot).first && feed(foot).first && world.BlockAt(foot).Key() == young.Key);
			// Under a roof it waits, and says why; with someone there too.
			world.SetBlock(foot + glm::ivec3(0, 2, 0), id("schiste"));
			const auto [spent, told] = feed(foot);
			CHECK(!spent && !told.empty() && world.BlockAt(foot).Key() == young.Key);
			world.SetBlock(foot + glm::ivec3(0, 2, 0), kAir);
			world.Occupied = [&](const glm::ivec3& at) { return at == foot + glm::ivec3(0, 1, 0); };
			CHECK(!feed(foot).first && world.BlockAt(foot).Key() == young.Key);
			world.Occupied = {};
			world.SetBlock(foot + glm::ivec3(1, 0, 0), id("planches"));   // what was built stays
			CHECK(feed(foot).first);
			CHECK(world.BlockAt(foot).Key() == young.Stem && count(young.Stem) >= 3 && count(young.Top) >= 1 && count("planches") == 1);
			std::printf("%s: %d of its stem, %d of its top\n", young.Key, count(young.Stem), count(young.Top));
			if (young.Top != std::string("bulbe")) CHECK(world.GetBlock(foot + glm::ivec3(-1, 0, 0)) == kAir && count(young.Top) > 20);
			for (int y = 10; y < 40; ++y) for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) if (world.GetBlock({ x, y, z }) != kAir) world.SetBlock({ x, y, z }, kAir);
		}
		// By itself, in the light only.
		world.SetBlock(foot, id("pousse"));
		RandomTicks ticks(6);
		const auto wait = [&](RandomTicks& with, const auto& done) { int i = 0; for (; i < 60 * 60 * 40 && !done(); ++i) with.Update(world, glm::vec3(foot), 2.0f, 1.0f / 60.0f); return i; };
		CHECK(wait(ticks, [&] { return world.BlockAt(foot).Key() == "lamellier"; }) < 60 * 60 * 40);
		for (int y = 10; y < 40; ++y) for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) if (world.GetBlock({ x, y, z }) != kAir) world.SetBlock({ x, y, z }, kAir);
		// Leaves hold saplings.
		Random dice(8);
		int found = 0;
		for (int i = 0; i < 2000; ++i) for (const Drop& drop : f.Blocks.Get(id("lamelles")).Leaves({ world, foot }, dice)) found += drop.Item == "pousse";
		CHECK(found > 50 && found < 160);
		// A field, with and without water.
		const auto field = [&](bool watered, bool stopped)
		{
			int grown = 0;
			for (std::uint64_t seed = 1; seed <= 6; ++seed)
			{
			for (int z = 12; z <= 20; ++z) for (int x = 12; x <= 20; ++x) { world.SetBlock({ x, 9, z }, id("terreau")); world.SetBlock({ x, 10, z }, id("thermelle")); }
			world.SetBlock(foot, watered ? id("arroseur") : kAir);
			if (stopped) world.SetBlock(foot + glm::ivec3(1, 0, 0), id("muette"), 1);   // in the place of one crop
			RandomTicks same(seed);
			for (int i = 0; i < 60 * 90; ++i) same.Update(world, glm::vec3(foot), 1.0f, 1.0f / 60.0f);
			for (int z = 12; z <= 20; ++z) for (int x = 12; x <= 20; ++x) if (world.BlockAt({ x, 10, z }).Grows()) grown += world.GetMeta({ x, 10, z });
			}
			return grown;
		};
		const int dry = field(false, false), wet = field(true, false), held = field(true, true);
		std::printf("six fields after a minute and a half: %d dry, %d watered, %d with the sprinkler stopped\n", dry, wet, held);
		CHECK(wet * 10 > dry * 14 && wet < dry * 3 && held <= dry && held * 10 > dry * 9);
		// Fed: a crop is a step further, a ripe one takes nothing; moss is covered.
		world.SetBlock({ 12, 10, 12 }, id("thermelle"));
		CHECK(feed({ 12, 10, 12 }).first && world.GetMeta({ 12, 10, 12 }) == 1 && feed({ 12, 10, 12 }).first && feed({ 12, 10, 12 }).first);
		CHECK(!feed({ 12, 10, 12 }).first && !feed({ 12, 10, 12 }).second.empty());
		for (int z = 2; z <= 8; ++z) for (int x = 2; x <= 8; ++x) world.SetBlock({ x, 9, z }, id("tapis"));
		CHECK(feed({ 5, 9, 5 }).first && count("frisette") > 4 && !feed({ 28, 9, 28 }).first);
	}

	void TestCrops(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		for (auto& [at, column] : world.Columns()) column.Lit = true;
		std::vector<Drop> left;
		Random dice(5);
		world.OnBroken = [&](const BrokenBlock& broken, const Block& block) { left = block.Leaves(broken, dice); };
		const BlockId loam = f.Blocks.Find("terreau"), crop = f.Blocks.Find("thermelle"), dusk = f.Blocks.Find("perlune");
		const auto sow = [&](const glm::ivec3& at, int beds, BlockId what) { for (int i = 1; i <= beds; ++i) world.SetBlock(at - glm::ivec3(0, i, 0), loam); world.SetBlock(at, what); };
		CHECK(!f.Blocks.Get(crop).CanStay(world, { 3, 10, 3 }));      // not on rock
		{
			// Who tries is told how to do it.
			BlockHit target;
			target.Hit = true;
			target.Block = { 3, 9, 3 };
			target.Side = Face::Up;
			UseContext context{ world, target, glm::vec3(0.0f), glm::vec3(0.0f) };
			CHECK(!f.Items.Find("thermelle")->Use(context));
			CHECK(context.Told.find("Dirt") != std::string::npos);
			context.Told.clear();
			world.SetBlock({ 12, 9, 3 }, loam);
			context.Target.Block = { 12, 9, 3 };
			CHECK(f.Items.Find("thermelle")->Use(context));
			CHECK(world.GetBlock({ 12, 10, 3 }) == crop && context.Told.empty());
		}
		sow({ 3, 10, 3 }, 3, crop);
		sow({ 6, 10, 3 }, 1, crop);
		sow({ 9, 10, 3 }, 1, dusk);
		world.Break({ 6, 10, 3 });                                     // too early: only what was sown
		CHECK(left.size() == 1 && left[0].Item == "thermelle");
		world.SetBlock({ 6, 10, 3 }, crop);
		RandomTicks ticks(4);
		for (int i = 0; i < 60 * 60 * 25 && world.GetMeta({ 6, 10, 3 }) + world.GetMeta({ 3, 10, 3 }) < 6; ++i) ticks.Update(world, { 5, 10, 5 }, 2.0f, 1.0f / 60.0f);
		CHECK(world.GetMeta({ 3, 10, 3 }) == CropBlock::kRipe && world.GetMeta({ 6, 10, 3 }) == CropBlock::kRipe);
		CHECK(world.GetBlock({ 9, 10, 3 }) == dusk && world.GetMeta({ 9, 10, 3 }) == 0);   // it waits for the dark
		world.Break({ 3, 10, 3 });
		CHECK(left.size() == 2 && left[0].Item == "epi_thermelle" && left[0].Count == 4);
		const auto& kind = dynamic_cast<const CropBlock&>(f.Blocks.Get(crop));
		for (int i = 0; i < 20; ++i)
		{
			const std::vector<Drop> picked = kind.Pick({ world, { 6, 10, 3 }, std::uint8_t(CropBlock::kRipe) }, dice);   // one seed stays in the ground
			CHECK(!picked.empty() && picked[0].Item == "epi_thermelle" && picked[0].Count == 2 && (picked.size() == 1 || picked[1].Count == 1));
		}
		world.Break({ 6, 10, 3 });
		CHECK(left[0].Count == 2);                                     // a thin bed gives less
		for (const char* key : { "epi_thermelle", "gousse_perlune", "galette", "rangement" }) CHECK(f.Items.Find(key));
	}

	void TestShelves(const Fixture& f)
	{
		Inventory bag, shelf;
		const Item& chisel = *f.Items.Find("burin_ocrelle");
		bag.Add(chisel, 1);
		bag.WearOut(0);
		bag.Add(*f.Items.Find("schiste"), 60);
		bag.Hand(0, shelf);
		bag.Hand(1, shelf);
		CHECK(shelf.At(0).What == &chisel && shelf.At(0).Wear == 1 && bag.At(0).Empty());
		CHECK(shelf.CountOf(*f.Items.Find("schiste")) == 50 && bag.CountOf(*f.Items.Find("schiste")) == 10);
		Inventory full;
		full.Add(*f.Items.Find("planches"), 50 * Inventory::kSlots);
		shelf.Hand(1, full);
		CHECK(shelf.At(1).Count == 50 && !shelf.IsEmpty() && Inventory().IsEmpty());   // no room: it stays

		// Taken in hand: from the belt, then from the bag to a free place of the belt, then in exchange.
		{
			const Item &stone = *f.Items.Find("schiste"), &planks = *f.Items.Find("planches"), &lamp = *f.Items.Find("lampion");
			Inventory one;
			one.Load("schiste:3;planches:4;-:0;-:0;-:0;-:0;-:0;-:0;lampion:5;", f.Items);
			CHECK(one.Bring(planks) && one.Selected() == 1);
			CHECK(one.Bring(lamp) && one.Selected() >= 2 && one.Held().Count == 5 && one.At(Inventory::kBelt).Empty() && one.At(1).Count == 4);
			CHECK(!one.Bring(chisel) && one.Held().What == &lamp);
			one.Load("schiste:3;schiste:3;schiste:3;schiste:3;schiste:3;schiste:3;schiste:3;schiste:3;lampion:5;", f.Items);
			one.Select(6);
			CHECK(one.Bring(lamp) && one.Selected() == 6 && one.Held().What == &lamp && one.At(Inventory::kBelt).What == &stone && one.At(Inventory::kBelt).Count == 3);
			// The next one: the most worn first, never from the belt.
			one.Load("-:0;burin_ocrelle:1:9;-:0;-:0;-:0;-:0;-:0;-:0;burin_ocrelle:1:2;burin_ocrelle:1:7;", f.Items);
			one.Select(0);
			CHECK(one.Refill(chisel) && one.Held().Wear == 7 && one.At(Inventory::kBelt + 1).Empty() && one.At(1).Wear == 9);
			CHECK(!one.Refill(chisel));
			one.TakeOne(0);
			CHECK(one.Refill(chisel) && one.Held().Wear == 2);
			one.TakeOne(0);
			CHECK(!one.Refill(chisel) && one.Held().Empty());
		}

		// What one reads about a thing.
		{
			const auto says = [&](const std::string& stack, const char* what) { return Facts::Sheet(ItemStack::Load(stack, f.Items)).find(what) != std::string::npos; };
			CHECK(says("burin_ferrane:1", "Iron Pickaxe\n") && says("burin_ferrane:1", "times faster than by hand"));
			const int life = f.Items.Find("burin_ferrane")->Lifetime();
			CHECK(says("burin_ferrane:1:7", ("Uses left: " + std::to_string(life - 7) + " of " + std::to_string(life)).c_str()));
			CHECK(says("casque_ferrane:1", "Blows hurt 5% less") && says("casque_ferrane:1", "All three: blows hurt less"));
			CHECK(says("ragout:1", "+70 warmth, +30 vigour") && says("ragout:1", ", 4 min"));
			CHECK(says("anneau_four:1", "Molten glass does not burn you") && Facts::Sheet(ItemStack::Load("schiste:9", f.Items)) == f.Items.Find("schiste")->Name());
			CHECK(Facts::Number(7.0f) == "7" && Facts::Number(7.46f) == "7.5" && Facts::Sheet({}).empty());
			std::size_t longest = 0, rows = 0;
			for (std::size_t id = 0; id < f.Items.Count(); ++id)
			{
				const auto lines = Facts::Of({ &f.Items.Get(ItemId(id)), 1 });
				rows = std::max(rows, lines.size());
				for (const std::string& line : lines) longest = std::max(longest, line.size());
			}
			std::printf("facts: %zu lines at most, %zu letters\n", rows, longest);
			CHECK(rows <= 6 && longest < 72);
		}

		// Tidied: full stacks, one kind after the other, the belt and what has its own wear left alone.
		{
			const Item &stone = *f.Items.Find("schiste"), &planks = *f.Items.Find("planches");
			Inventory mess;
			mess.Load("schiste:3;-:0;-:0;-:0;-:0;-:0;-:0;-:0;planches:30;burin_ocrelle:1:7;-:0;schiste:20;planches:40;schiste:45;burin_ocrelle:1:2;", f.Items);
			const int stones = mess.CountOf(stone), boards = mess.CountOf(planks);
			mess.Tidy(Inventory::kBelt);
			CHECK(mess.At(0).Count == 3 && mess.At(1).Empty());
			CHECK(mess.CountOf(stone) == stones && mess.CountOf(planks) == boards && mess.CountOf(chisel) == 2);
			int used = 0, wear = 0;
			bool gap = false, ordered = true;
			for (int slot = Inventory::kBelt; slot < Inventory::kSlots; ++slot)
			{
				const ItemStack& one = mess.At(slot);
				if (one.Empty()) { gap = true; continue; }
				ordered = ordered && !gap && (slot == Inventory::kBelt || mess.At(slot - 1).What->Id() <= one.What->Id());
				++used;
				wear += one.Wear;
			}
			CHECK(ordered && used == 6 && wear == 9);
			// Only what the chest knows goes there, from the bag alone.
			Inventory chest;
			chest.Add(stone, 1);
			CHECK(mess.Match(chest, Inventory::kBelt) == stones - 3 && chest.CountOf(stone) == stones - 2);
			CHECK(mess.CountOf(stone) == 3 && mess.CountOf(planks) == boards && chest.CountOf(planks) == 0);
			Inventory packed;
			packed.Add(planks, planks.MaxStack() * Inventory::kSlots - 10);
			CHECK(mess.Match(packed, Inventory::kBelt) == 10 && mess.CountOf(planks) == boards - 10);   // no room for the rest
		}

		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		player.Pitch = -1.5f;
		player.Keeps = [](const glm::ivec3&) { return true; };
		PlayerIntent mine;
		mine.Break = true;
		for (int i = 0; i < 600; ++i) player.Update(world, mine, 1.0f / 60.0f);
		CHECK(world.GetBlock({ 8, 9, 8 }) != kAir);
		world.SetBlock({ 8, 9, 8 }, f.Blocks.Find("rangement"));
		PlayerIntent use;
		use.Use = true;
		player.Update(world, {}, 1.0f / 60.0f);
		player.Update(world, use, 1.0f / 60.0f);
		CHECK(player.TakeOpened() == Station::Shelf && player.OpenedAt() == glm::ivec3(8, 9, 8));
	}

	void TestWeather(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		for (auto& [at, column] : world.Columns()) column.Data.Light.fill(UniformLight(true));
		TileSet tiles;
		Weather weather(tiles, 7);
		int wet = 0;
		constexpr int kSteps = 20000;                                  // 20 days
		for (int i = 0; i < kSteps; ++i) { weather.Update(float(i) * 0.001f, Fall::Rain, false, 1.2f); wet += weather.Strength() > 0.5f; }
		std::printf("it rains %d%% of the time\n", wet * 100 / kSteps);
		CHECK(wet > kSteps / 20 && wet < kSteps / 2);
		for (int i = 0; i < 100; ++i) weather.Update(1.0f, Fall::Rime, true, 0.2f);
		CHECK(weather.Kind() == Fall::Rime && weather.Strength() == 1.0f && weather.WarmthRate() < 0.0f);
		FrameView view;
		view.Eye = { 16.0f, 20.0f, 16.0f };
		const float far = view.ViewDistance;
		weather.Apply(world, view);
		CHECK(view.Bodies.size() > 100 && view.Bodies.size() <= 300 && view.ViewDistance < far);
		for (const BodyPart& part : view.Bodies) if (glm::length(part.Center - view.Eye) > 16.0f) CHECK(false);
		// A pane of glass over it is enough, and what falls stops at its top.
		const BlockId glass = f.Blocks.Find("vitrail");
		CHECK(glass != kAir);
		for (int z = 0; z < 32; ++z) for (int x = 0; x < 32; ++x) world.SetBlock({ x, 30, z }, glass);
		CHECK(world.RoofOver(16, 16) == 31.0f);
		FrameView inside;
		inside.Eye = view.Eye;
		weather.Apply(world, inside);
		CHECK(inside.Bodies.empty());
		FrameView above;
		above.Eye = { 16.0f, 33.0f, 16.0f };
		weather.Apply(world, above);
		CHECK(!above.Bodies.empty());
		for (const BodyPart& part : above.Bodies) if (part.Center.y - part.Half.y < 30.999f) CHECK(false);
		Surroundings open, roof;
		open.Weather = roof.Weather = weather.WarmthRate();
		roof.Sheltered = true;
		CHECK(Vitals::WarmthRate(open) < Vitals::WarmthRate(roof));
	}

	void TestSnow(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		for (auto& [at, column] : world.Columns()) { column.Data.Light.fill(UniformLight(true)); column.Lit = true; }
		const BlockId snow = f.Blocks.Find("neige"), glass = f.Blocks.Find("vitrail");
		const int ground = int(world.RoofOver(5, 5));
		const glm::ivec3 open(5, ground, 5), covered(7, ground, 5);
		world.SetBlock({ 7, ground + 6, 5 }, glass);
		CHECK(SnowCover::Gather(world, 5, 5, 2) && SnowCover::Gather(world, 5, 5, 2) && !SnowCover::Gather(world, 5, 5, 2));
		CHECK(world.GetBlock(open) == snow && world.GetMeta(open) == 1 && !world.TraitsAt(open).Solid);
		SnowCover::Gather(world, 7, 5, 3);
		CHECK(world.GetBlock(covered) == kAir && world.GetBlock({ 7, ground + 7, 5 }) != kAir);   // on the glass, not under it
		CHECK(world.RoofOver(5, 5) == float(ground));                  // one walks through it
		CHECK(SnowCover::Melt(world, 5, 5) && SnowCover::Melt(world, 5, 5) && !SnowCover::Melt(world, 5, 5));
		CHECK(world.GetBlock(open) == kAir);

		SnowCover cover(3);
		const glm::vec3 center(16.0f, float(ground), 16.0f);
		const auto white = [&] { int count = 0; for (int z = 0; z < 16; ++z) for (int x = 0; x < 16; ++x) count += world.GetBlock({ x, ground, z }) == snow; return count; };
		for (int i = 0; i < 1500; ++i) cover.Update(world, center, 1.0f, [](int, int) { return false; }, 0.2f);
		CHECK(white() == 0);                                           // not in a warm country
		for (int i = 0; i < 1500; ++i) cover.Update(world, center, 1.0f, [](int, int) { return true; }, 0.2f);
		std::printf("snow on %d cells of 256\n", white());
		CHECK(white() > 230);
		for (int i = 0; i < 40000; ++i) cover.Update(world, center, 0.0f, [](int, int) { return true; }, 0.2f);
		CHECK(white() < 20);
	}

	// ---- What one likes, and the list of the worlds ----
	// The small map: from above, then in a cave, without the caves one is not in.
	void TestNearMap(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId rock = f.Blocks.Find("schiste"), planks = f.Blocks.Find("planches");
		NearMap map(f.Tiles);
		const glm::vec3 feet(16.5f, 10.0f, 16.5f);
		const auto look = [&](const glm::vec3& at, bool closed = false) { for (int i = 0; i < 120; ++i) map.Update(world, at, closed); };
		const auto light = [](const glm::vec3& color) { return color.x + color.y + color.z; };
		look(feet);
		const glm::vec3 ground = map.ColorAt(20, 20);
		CHECK(!map.Under() && light(ground) > 0.01f && map.ColorAt(12, 25) == ground);
		CHECK(map.ColorAt(16, -20) == glm::vec3(0.0f));                 // that is not loaded
		world.SetBlock({ 20, 10, 20 }, planks);
		look(feet);
		CHECK(map.ColorAt(20, 20) != ground);                           // what is built shows
		CHECK(light(map.ColorAt(21, 20)) < light(ground) && map.ColorAt(23, 23) == ground);   // and shades what is behind it
		MapPicture picture;
		map.Draw(feet, 1.0f, picture);
		CHECK(picture.Cells.size() == std::size_t(MapPicture::kSide * MapPicture::kSide) && picture.Middle.x >= MapPicture::kShown * 0.5f && picture.Middle.x < MapPicture::kSide - MapPicture::kShown * 0.5f + 1.0f);
		CHECK(picture.Cells[std::size_t(int(picture.Middle.y) + 4) * MapPicture::kSide + std::size_t(int(picture.Middle.x) + 4)] == MapPicture::Pack(map.ColorAt(20, 20)));

		// Two rooms under the rock, and a wall between them.
		for (int z = 8; z < 25; ++z) for (int x = 2; x < 30; ++x) world.SetBlock({ x, 3, z }, planks);
		for (int z = 10; z < 22; ++z) for (int x = 4; x < 28; ++x) if (x != 16) for (int y = 4; y < 7; ++y) world.SetBlock({ x, y, z }, kAir);
		{
			ColumnNeighbourhood around;
			CHECK(world.Neighbourhood({ 0, 0 }, &Column::Generated, around));
			world.Find({ 0, 0 })->Data.Light = BuildLight(around, f.Blocks.TraitsTable());
		}
		look({ 10.5f, 4.0f, 15.5f });
		CHECK(map.Under());
		CHECK(light(map.ColorAt(8, 15)) > 0.01f && light(map.ColorAt(20, 15)) == 0.0f);   // its own room, not the other
		CHECK(light(map.ColorAt(16, 15)) > 0.0f && light(map.ColorAt(16, 15)) < light(map.ColorAt(8, 15)));   // the wall, darker
		for (int y = 4; y < 6; ++y) world.SetBlock({ 16, y, 15 }, kAir);
		look({ 10.5f, 4.0f, 15.5f });
		CHECK(light(map.ColorAt(20, 15)) > 0.01f);                      // through the door
		look(feet);
		CHECK(!map.Under() && light(map.ColorAt(12, 25)) > 0.01f);
		look(feet, true);
		CHECK(map.Under());                                              // where there is no sky
		map.Forget();
		CHECK(!map.Under() && map.ColorAt(12, 25) == glm::vec3(0.0f));

		map.Update(world, feet, false);
		const double above = Milliseconds([&] { for (int i = 0; i < 100; ++i) map.Update(world, feet, false); }) / 100.0, drawn = Milliseconds([&] { for (int i = 0; i < 100; ++i) map.Draw(feet, 0.0f, picture); }) / 100.0;
		look(feet, true);
		const double under = Milliseconds([&] { for (int i = 0; i < 100; ++i) map.Update(world, feet, true); }) / 100.0;
		std::printf("small map: %.3f ms a frame above, %.3f ms under, %.3f ms to draw\n", above, under, drawn);
		CHECK(above + drawn < 1.0 && under + drawn < 1.0);
	}

	void TestSettings()
	{
		Settings mine;
		mine.ViewDistance = 7;
		mine.MouseSpeed = 1.4f;
		mine.TurnedMouse = mine.ShowsFps = true;
		mine.NamesBlocks = mine.GivesTips = mine.ShowsMap = false;
		CHECK(Settings::Read(mine.Write()) == mine);
		CHECK(Settings::Read("") == Settings());
		const Settings odd = Settings::Read("view=900\nfield=abc\nvolume=-3\nunknown=1\nturned\n");
		CHECK(odd.ViewDistance == Settings::kFarthest && odd.FieldOfView == Settings().FieldOfView && odd.Volume == 0.0f && !odd.TurnedMouse);
	}

	void TestWorldList()
	{
		const std::filesystem::path home = std::filesystem::temp_directory_path() / "strates-worlds-test", folder = home / "Mondes";
		std::filesystem::remove_all(home);
		const WorldList list(folder.string());
		CHECK(list.All().empty());
		const auto make = [&](const char* name, int day)
		{
			std::filesystem::create_directories(folder / name);
			std::ofstream(folder / name / "partie.txt") << "graine=42\nheure=0.3 " << day << "\n";
		};
		make("Home", 3);
		make("Old", 12);
		std::filesystem::last_write_time(folder / "Old" / "partie.txt", std::filesystem::file_time_type::clock::now() - std::chrono::hours(50));
		std::filesystem::create_directories(folder / "Empty");   // not a world
		const std::vector<WorldList::World> all = list.All();
		CHECK(all.size() == 2 && all[0].Name == "Home" && all[0].Day == 3 && all[0].Seed == 42 && all[1].Day == 12 && all[1].DaysAgo == 2);
		CHECK(list.Fresh("Home") == "Home 2" && list.Fresh("Away") == "Away");
		CHECK(WorldList::Cleaned("  a/b:c?. ") == "abc" && WorldList::Cleaned("..") == "New world" && WorldList::Cleaned("") == "New world");
		CHECK(WorldList::Cleaned("con") != "con" && WorldList::Cleaned("COM1.x") != "COM1.x" && WorldList::Cleaned("Concrete") == "Concrete");
		CHECK(!list.Remove("Empty") && !list.Remove("Nowhere") && !list.Remove(""));
		CHECK(list.Remove("Home") && list.All().size() == 1);
		CHECK(std::filesystem::exists(home / "Deleted worlds" / "Home" / "partie.txt"));   // nothing is lost
		make("Home", 1);
		CHECK(list.Remove("Home") && std::filesystem::exists(home / "Deleted worlds" / "Home 2" / "partie.txt"));
		CHECK(WorldList::SeedOf("") == 0 && WorldList::SeedOf("  ") == 0 && WorldList::SeedOf("42") == 42);
		CHECK(WorldList::SeedOf("moss") != 0 && WorldList::SeedOf("moss") == WorldList::SeedOf(" moss") && WorldList::SeedOf("moss") != WorldList::SeedOf("rock"));
		std::filesystem::remove_all(home);
	}

	void TestOutline(const Fixture& f)
	{
		const glm::vec3 none(0.0f), all(1.0f);
		BoxList cube, slab, stair, halves;
		cube.Add(none, all);
		slab.Add(none, { 1.0f, 0.5f, 1.0f });
		stair.Add(none, { 1.0f, 0.5f, 1.0f });
		stair.Add({ 0.5f, 0.5f, 0.0f }, all);
		halves.Add(none, { 0.5f, 1.0f, 1.0f });
		halves.Add({ 0.5f, 0.0f, 0.0f }, all);
		CHECK(Outline::EdgesOf(cube).size() == 12 && Outline::EdgesOf(slab).size() == 12);
		CHECK(Outline::EdgesOf(stair).size() == 18);                   // six corners in profile: 2 x 6 + 6
		CHECK(Outline::EdgesOf(halves).size() == 12);                  // no line where they meet
		for (const Edge& edge : Outline::EdgesOf(slab)) CHECK(edge.From.y <= 0.5f && edge.To.y <= 0.5f);

		World world(f.Blocks);
		Flatland(world, f);
		std::size_t most = 0;
		for (std::size_t id = 1; id < f.Blocks.Count(); ++id)
			for (std::uint8_t meta = 0; meta < 4; ++meta)
			{
				const Block& block = f.Blocks.Get(BlockId(id));
				if (!block.Traits().Visible || block.Traits().Fluid) continue;
				world.SetBlock({ 5, 60, 5 }, block.Id(), meta);
				const std::vector<Edge> edges = Outline::EdgesOf(Outline::Seen(world, { 5, 60, 5 }));
				most = std::max(most, edges.size());
				if (edges.size() < 12) { std::printf("%s\n", block.Key().c_str()); CHECK(false); }
			}
		std::printf("at most %zu edges around a block\n", most);
		world.SetBlock({ 5, 60, 5 }, f.Blocks.Find("frisette"));
		for (const CellBox& box : Outline::Seen(world, { 5, 60, 5 })) CHECK(box.High.y < 0.75f && box.High.x - box.Low.x < 0.75f);
	}

	// StratesTests --hollows --seed=N: the great rooms around the start, and those of the bones seen from above.
	void ShowHollows(const Fixture& f, std::uint32_t seed)
	{
		const TerraceGenerator land(f.Blocks, seed);
		for (int sz = -6; sz <= 6; ++sz) for (int sx = -6; sx <= 6; ++sx)
		{
			const auto hollow = land.HollowIn(sx, sz);
			if (!hollow || hollow->What != Hollow::Kind::Bones) continue;
			const glm::ivec3 middle = hollow->Middle;
			std::printf("bones at %d %d %d, %.0f wide, %.0f high\n", middle.x, middle.y, middle.z, hollow->Wide, hollow->High);
			World world(f.Blocks);
			const ColumnPos at = ColumnPos::Of(middle.x, middle.z);
			for (int z = at.Z - 2; z <= at.Z + 2; ++z) for (int x = at.X - 2; x <= at.X + 2; ++x) { Column& column = world.Add({ x, z }); column.Data = land.Generate({ x, z }); column.Generated = true; }
			for (int z = -20; z <= 20; ++z)
			{
				for (int x = -20; x <= 20; ++x)
				{
					char mark = '#';
					for (int y = middle.y + int(hollow->High); y > 4 && mark != 'O'; --y)
						if (const std::string& key = world.BlockAt({ middle.x + x, y, middle.z + z }).Key(); key == "os_geant") mark = 'O';
						else if (key == "ambre_bloc") mark = 'a';
						else if (key == "sable_os" && mark == '#') mark = '.';
					std::putchar(mark);
				}
				std::putchar('\n');
			}
		}
	}

	// StratesTests --find=block --seed=N: where the nearest ones are, to go and look at them.
	void FindBlock(const Fixture& f, const std::string& key, std::uint32_t seed, const std::string& where)
	{
		const TerraceGenerator terraces(f.Blocks, seed);
		const FoldGenerator fold(f.Blocks, seed);
		const KilnGenerator kiln(f.Blocks, seed);
		const WorldGenerator& generator = where == "--above" ? static_cast<const WorldGenerator&>(fold) : where == "--below" ? static_cast<const WorldGenerator&>(kiln) : terraces;
		const BlockId wanted = f.Blocks.Find(key);
		for (int z = -14; z < 14; ++z)
			for (int x = -14; x < 14; ++x)
			{
				const ColumnData column = generator.Generate({ x, z });
				for (int s = 0; s < kSectionsHigh; ++s)
					for (int cell = 0; cell < kSectionVolume; ++cell)
						if (column.Blocks[std::size_t(s)]->Ids[std::size_t(cell)] == wanted)
						{
							// --open: only those one sees from the east, standing back a little.
							if (where == "--open")
							{
								const int cx = cell & kSectionMask;
								bool open = cx < kSectionSize - 6;
								for (int k = 1; open && k < 6; ++k) open = column.Blocks[std::size_t(s)]->Ids[std::size_t(cell + k)] == kAir;
								if (!open) continue;
							}
							const int bx = x * kSectionSize + (cell & kSectionMask), bz = z * kSectionSize + ((cell >> kSectionBits) & kSectionMask);
							std::printf("%d %d %d (%s)\n", bx, s * kSectionSize + (cell >> (2 * kSectionBits)), bz, generator.BiomeAt(bx, bz).Name.c_str());
						}
			}
		for (int z = -2; z < 2; ++z) for (int x = -2; x < 2; ++x)
			if (const auto hamlet = generator.HamletIn(x, z)) std::printf("hamlet %d %d %d (%s)\n", hamlet->x, hamlet->y, hamlet->z, generator.BiomeAt(hamlet->x, hamlet->z).Name.c_str());
	}

	// StratesTests --where: where each block lies in the worlds as they are made. Writes the lines of
	// Game/Progress/Whereabouts.inl; to run again when a generator changes (TestGuide tells when).
	struct Lie
	{
		std::array<int, kWorldHeight> Heights{};
		std::map<std::string, int> Countries;
		int Total = 0, Open = 0, Columns = 0;   // cells, those on the ground, and columns that hold some
	};
	struct Survey { std::map<BlockId, Lie> Found; std::map<std::string, int> Looked; };   // cells looked at, by country

	Survey SurveyRealm(const Fixture& f, int realm, int seeds, int across, int stride)
	{
		std::vector<Survey> parts(static_cast<std::size_t>(seeds));
		std::vector<std::thread> crew;
		for (int s = 0; s < seeds; ++s) crew.emplace_back([&, s]
		{
			const std::uint32_t seed = 1000u + 77u * std::uint32_t(s);
			std::unique_ptr<WorldGenerator> land;
			if (realm == 0) land = std::make_unique<TerraceGenerator>(f.Blocks, seed);
			else if (realm == 1) land = std::make_unique<FoldGenerator>(f.Blocks, seed);
			else land = std::make_unique<KilnGenerator>(f.Blocks, seed);
			Survey& out = parts[std::size_t(s)];
			for (int z = 0; z < across; ++z) for (int x = 0; x < across; ++x)
			{
				const ColumnPos at{ (x - across / 2) * stride, (z - across / 2) * stride };
				const ColumnData column = land->Generate(at);
				std::array<std::string, (kSectionSize * kSectionSize)> country;
				std::array<int, (kSectionSize * kSectionSize)> ground;
				for (int cell = 0; cell < (kSectionSize * kSectionSize); ++cell)
				{
					const int bx = at.X * kSectionSize + (cell & kSectionMask), bz = at.Z * kSectionSize + (cell >> kSectionBits);
					country[std::size_t(cell)] = land->BiomeAt(bx, bz).Name;
					ground[std::size_t(cell)] = land->GroundHeight(bx, bz);
					++out.Looked[country[std::size_t(cell)]];
				}
				std::set<BlockId> here;
				for (int part = 0; part < kSectionsHigh; ++part) for (int cell = 0; cell < kSectionVolume; ++cell)
				{
					const BlockId id = column.Blocks[std::size_t(part)]->Ids[std::size_t(cell)];
					if (id == kAir) continue;
					const int flat = cell & ((kSectionSize * kSectionSize) - 1), y = part * kSectionSize + (cell >> (2 * kSectionBits));
					Lie& lie = out.Found[id];
					++lie.Heights[std::size_t(y)];
					++lie.Countries[country[std::size_t(flat)]];
					++lie.Total;
					lie.Open += y >= ground[std::size_t(flat)];
					here.insert(id);
				}
				for (const BlockId id : here) ++out.Found[id].Columns;
			}
		});
		for (std::thread& one : crew) one.join();
		Survey all;
		for (const Survey& part : parts)
		{
			for (const auto& [name, count] : part.Looked) all.Looked[name] += count;
			for (const auto& [id, lie] : part.Found)
			{
				Lie& into = all.Found[id];
				for (std::size_t y = 0; y < lie.Heights.size(); ++y) into.Heights[y] += lie.Heights[y];
				for (const auto& [name, count] : lie.Countries) into.Countries[name] += count;
				into.Total += lie.Total; into.Open += lie.Open; into.Columns += lie.Columns;
			}
		}
		return all;
	}

	void SurveyWhere(const Fixture& f)
	{
		for (int realm = 0; realm < 3; ++realm)
		{
			const Survey all = SurveyRealm(f, realm, 4, 26, 7);
			for (const auto& [id, lie] : all.Found)
			{
				if (lie.Columns < 8) continue;
				const auto height = [&](float share) { int left = int(share * float(lie.Total)); for (int y = 0; y < kWorldHeight; ++y) if ((left -= lie.Heights[std::size_t(y)]) < 0) return y; return kWorldHeight - 1; };
				int best = 0, most = -1;
				for (int y = 2; y + 2 < kWorldHeight; ++y) { int near = 0; for (int d = -2; d <= 2; ++d) near += lie.Heights[std::size_t(y + d)]; if (near > most) { most = near; best = y; } }
				if (float(most) < 1.35f * 5.0f * float(lie.Total) / float(height(0.99f) - height(0.01f) + 1)) best = -1;   // as many everywhere
				float densest = 0.0f;
				std::map<std::string, float> dense;
				for (const auto& [name, looked] : all.Looked) if (looked > 2000) { const auto it = lie.Countries.find(name); dense[name] = it == lie.Countries.end() ? 0.0f : float(it->second) / float(looked); densest = std::max(densest, dense[name]); }
				std::string in;
				std::size_t many = 0;
				for (const auto& [name, much] : dense) if (much > densest * 0.12f) { in += (in.empty() ? "" : ", ") + name; ++many; }
				std::printf("{ \"%s\", %d, %d, %d, %d, %s, \"%s\" },   // %d in %d columns\n", f.Blocks.Get(id).Key().c_str(), realm, height(0.01f), height(0.99f), best, lie.Open * 2 > lie.Total ? "true" : "false", many * 10 >= dense.size() * 8 ? "" : in.c_str(), lie.Total, lie.Columns);
			}
		}
	}

	// StratesTests --relief=file.ppm --seed=N: the land from above, a pixel for two blocks, and how high it is.
	void ShowRelief(const Fixture& f, const std::string& path, std::uint32_t seed)
	{
		const TerraceGenerator land(f.Blocks, seed);
		constexpr int kSize = 900;
		std::vector<int> heights(std::size_t(kSize * kSize));
		std::vector<std::thread> crew;
		for (int part = 0; part < 4; ++part) crew.emplace_back([&, part] { for (int i = part; i < kSize * kSize; i += 4) heights[std::size_t(i)] = land.GroundHeight((i % kSize - kSize / 2) * 2, (i / kSize - kSize / 2) * 2); });
		for (std::thread& one : crew) one.join();
		std::ofstream out(path, std::ios::binary);
		out << "P6\n" << kSize << ' ' << kSize << "\n255\n";
		std::array<int, 16> bands{};
		int walls = 0;
		for (int i = 0; i < kSize * kSize; ++i)
		{
			const int here = heights[std::size_t(i)], west = i % kSize ? heights[std::size_t(i - 1)] : here, north = i >= kSize ? heights[std::size_t(i - kSize)] : here;
			++bands[std::size_t(here / 16)];
			walls += std::abs(here - west) > 8;
			const float light = std::clamp(1.0f + 0.07f * float(2 * here - west - north), 0.35f, 1.5f), t = float(here - 40) / 130.0f;
			const glm::vec3 color = here <= kSeaLevel ? glm::vec3(40, 90, 150) : here > TerraceGenerator::kSnowLine ? glm::vec3(225, 230, 240) : glm::mix(glm::vec3(80, 150, 110), glm::vec3(150, 120, 130), std::clamp(t * 2.0f, 0.0f, 1.0f));
			for (int c = 0; c < 3; ++c) out.put(char(std::uint8_t(std::clamp(color[c] * (here <= kSeaLevel ? 1.0f : light), 0.0f, 255.0f))));
		}
		std::printf("seed %u, highest %d, one step in %d is a wall, spawn at %.0f\n", seed, *std::max_element(heights.begin(), heights.end()), kSize * kSize / std::max(walls, 1), land.SpawnPoint().y);
		for (std::size_t band = 0; band < bands.size(); ++band) if (bands[band]) std::printf("  %3d: %.1f%%\n", int(band) * 16, 100.0f * float(bands[band]) / float(kSize * kSize));
		// The highest place and the deepest fall, to go and see them.
		const int top = int(std::max_element(heights.begin(), heights.end()) - heights.begin());
		int fall = 0, deepest = 0;
		for (int i = 6 * kSize + 6; i < kSize * kSize; ++i) for (const int over : { 6, 6 * kSize }) if (const int gap = std::abs(heights[std::size_t(i)] - heights[std::size_t(i - over)]); gap > deepest) { deepest = gap; fall = i; }
		std::printf("  highest at %d %d; a fall of %d blocks at %d %d\n", (top % kSize - kSize / 2) * 2, (top / kSize - kSize / 2) * 2, deepest, (fall % kSize - kSize / 2) * 2, (fall / kSize - kSize / 2) * 2);
		// The highest falls, and the lookouts.
		std::vector<Waterfall> falls;
		for (int z = -14; z < 14; ++z) for (int x = -14; x < 14; ++x) if (const auto fall = land.FallIn(x, z)) falls.push_back(*fall);
		std::sort(falls.begin(), falls.end(), [](const Waterfall& a, const Waterfall& b) { return a.Lip.y - a.Foot > b.Lip.y - b.Foot; });
		std::printf("  %d falls; the highest:", int(falls.size()));
		for (std::size_t i = 0; i < std::min<std::size_t>(falls.size(), 6); ++i) std::printf("  %d %d %d to %d, way %d %d;", falls[i].Lip.x, falls[i].Lip.y, falls[i].Lip.z, falls[i].Foot, falls[i].Way.x, falls[i].Way.y);
		std::printf("\n  lookouts:");
		for (int z = -3; z < 3; ++z) for (int x = -3; x < 3; ++x) if (const auto site = land.SiteIn(x, z); site && std::string(site->What->Name()) == "Lookout") std::printf("  %d %d %d;", site->Foot.x, site->Foot.y, site->Foot.z);
		std::printf("\n");
		// The nearest place of each country.
		std::map<std::string, glm::ivec3> countries;
		for (int i = 0; i < kSize * kSize; i += 7)
		{
			const int x = (i % kSize - kSize / 2) * 2, z = (i / kSize - kSize / 2) * 2, ground = heights[std::size_t(i)];
			if (ground < kSeaLevel + 4 || ground > 100) continue;
			const auto [found, fresh] = countries.try_emplace(land.BiomeAt(x, z).Name, x, ground, z);
			if (!fresh && x * x + z * z < found->second.x * found->second.x + found->second.z * found->second.z) found->second = { x, ground, z };
		}
		for (const auto& [name, at] : countries) std::printf("  %s: %d %d %d\n", name.c_str(), at.x, at.y, at.z);
		// Where the plants of the heights stand the thickest.
		int most = 0;
		glm::ivec3 meadow(0);
		for (int z = -30; z < 30; ++z) for (int x = -30; x < 30; ++x)
		{
			const int ground = land.GroundHeight(x * 32 + 16, z * 32 + 16);
			if (ground < 106 || ground > 124) continue;
			World world(f.Blocks);
			Column& column = world.Add({ x, z });
			column.Data = land.Generate({ x, z });
			column.Generated = true;
			int plants = 0;
			for (int i = 0; i < kSectionSize * kSectionSize; ++i) for (int y = 104; y < 130; ++y) { const std::string& key = world.BlockAt({ x * kSectionSize + i % kSectionSize, y, z * kSectionSize + i / kSectionSize }).Key(); plants += key == "fleur_cime" ? 4 : key == "touffe_cime"; }
			if (plants > most) { most = plants; meadow = { x * 32 + 16, ground, z * 32 + 16 }; }
		}
		std::printf("  the richest meadow of the heights: %d %d %d\n", meadow.x, meadow.y, meadow.z);
		int hamlets = 0, sites = 0;
		for (int z = -4; z < 4; ++z) for (int x = -4; x < 4; ++x) { hamlets += land.HamletIn(x, z).has_value(); sites += land.SiteIn(x, z).has_value(); }
		std::printf("  of 64 squares: %d hamlets, %d ruins\n", hamlets, sites);
	}

	// StratesTests --tiles=file.ppm: every tile, as the graphics card gets them.
	// StratesTests --start: what the first minutes ask for, and how far it is from where one appears, in many worlds.
	void ShowTiles(const Fixture& f, const std::string& path)
	{
		const std::vector<Pixel> atlas = f.Tiles.BuildAtlas().front();
		std::ofstream out(path, std::ios::binary);
		out << "P6\n" << kAtlasSize << ' ' << kAtlasSize << "\n255\n";
		for (const Pixel& p : atlas) for (const std::uint8_t c : { p.R, p.G, p.B }) out.put(char(p.A > 127 ? c : 40));
	}

	// StratesTests --icons=file.ppm: the picture of every item, as in the bag; --icons=file.ppm=drawn: only what is not a block.
	void ShowIcons(const Fixture& f, std::string path)
	{
		const bool drawn = path.ends_with("=drawn");
		if (drawn) path.resize(path.size() - 6);
		constexpr int kSize = 48, kCell = 56, kAcross = 18;
		std::vector<const Item*> items;
		for (std::size_t id = 0; id < f.Items.Count(); ++id)
			if (const Item& item = f.Items.Get(ItemId(id)); !drawn || !dynamic_cast<const BlockItem*>(&item) || Sprites::HasOwn(item.Key())) items.push_back(&item);
		const int wide = kAcross * kCell, high = (int(items.size()) + kAcross - 1) / kAcross * kCell;
		std::vector<Pixel> sheet(std::size_t(wide * high), Pixel{ 212, 196, 160, 255 });
		for (std::size_t i = 0; i < items.size(); ++i)
		{
			const std::vector<Pixel> picture = items[i]->Picture(f.Tiles, kSize);
			const int left = int(i) % kAcross * kCell + 4, top = int(i) / kAcross * kCell + 4;
			for (int y = 0; y < kSize; ++y) for (int x = 0; x < kSize; ++x) if (const Pixel& p = picture[std::size_t(y * kSize + x)]; p.A > 127) sheet[std::size_t((top + y) * wide + left + x)] = p;
		}
		std::ofstream out(path, std::ios::binary);
		out << "P6\n" << wide << ' ' << high << "\n255\n";
		for (const Pixel& p : sheet) for (const std::uint8_t c : { p.R, p.G, p.B }) out.put(char(c));
	}

	void SurveyStart(const Fixture& f)
	{
		static const char* wanted[] = { "lamellier", "ocrelle", "schiste", "bleuargile", "braisite", "ferrane", "verdine", "frisette", "bulbe" };
		std::printf("steps to the nearest one in the open (and to the nearest at all, with its depth)\nseed");
		for (const char* key : wanted) std::printf(" %17s", key);
		std::printf("  hamlet\n");
		for (std::uint32_t seed = 1; seed <= 12; ++seed)
		{
			const TerraceGenerator generator(f.Blocks, seed);
			const glm::ivec3 from(generator.SpawnPoint());
			std::map<BlockId, std::array<float, 3>> best;
			for (const char* key : wanted) best[f.Blocks.Find(key)] = { 999.0f, 999.0f, 0.0f };
			for (int z = -6; z < 7; ++z) for (int x = -6; x < 7; ++x)
			{
				const ColumnData column = generator.Generate({ (from.x >> kSectionBits) + x, (from.z >> kSectionBits) + z });
				const auto at = [&](int bx, int by, int bz) { return column.Blocks[std::size_t(by >> kSectionBits)]->Ids[std::size_t(((by & kSectionMask) << (2 * kSectionBits)) | (bz << kSectionBits) | bx)]; };
				for (int bz = 0; bz < kSectionSize; ++bz) for (int bx = 0; bx < kSectionSize; ++bx)
				{
					int ground = -1;
					for (int by = kSectionsHigh * kSectionSize - 1; by > 0; --by)
					{
						const BlockId id = at(bx, by, bz);
						if (ground < 0 && f.Blocks.Traits(id).Solid && f.Blocks.Get(id).GetMatter() != Matter::Fibre) ground = by;   // not the trees
						const auto found = best.find(id);
						if (found == best.end()) continue;
						const glm::vec3 gap = glm::vec3(((from.x >> kSectionBits) + x) * kSectionSize + bx, by, ((from.z >> kSectionBits) + z) * kSectionSize + bz) - glm::vec3(from);
						const float far = glm::length(glm::vec2(gap.x, gap.z));
						if (ground - by < 2) found->second[0] = std::min(found->second[0], far);
						if (const float all = glm::length(gap); all < found->second[1]) { found->second[1] = all; found->second[2] = float(std::max(0, ground - by)); }
					}
				}
			}
			std::printf("%4u", seed);
			for (const char* key : wanted) { const auto& one = best[f.Blocks.Find(key)]; std::printf("  %4.0f (%3.0f, %3.0f)", one[0], one[1], one[2]); }
			float hamlet = 9999.0f;
			for (int z = -3; z < 4; ++z) for (int x = -3; x < 4; ++x) if (const auto there = generator.HamletIn(x, z)) hamlet = std::min(hamlet, glm::length(glm::vec2(there->x - from.x, there->z - from.z)));
			std::printf("  %.0f  %s\n", hamlet, generator.BiomeAt(from.x, from.z).Name.c_str());
		}
	}

	// StratesTests --duels: someone who walks up to each creature and strikes, with what one has by then. How long it
	// takes, and what it costs: the outliers show at once.
	void SurveyDuels(const Fixture& f)
	{
		struct Gear { const char* Name; float Strength, Warding; };
		static const Gear none{ "stone", 7.5f, 0.12f }, iron{ "iron", 10.0f, 0.47f }, jade{ "jade", 12.5f, 0.48f }, heart{ "heart", 15.0f, 0.60f }, ember{ "ember", 17.5f, 0.63f };
		const std::map<std::string, Gear> later = { { "morterrain", iron }, { "voilier", jade }, { "plieuse", jade }, { "long_pli", jade }, { "sous_chant", jade }, { "choriste", jade }, { "inextinguible", heart }, { "vieille_geode", heart }, { "couronne", heart },
			{ "potelin", ember }, { "verrin", ember }, { "chauffeur", ember }, { "cru", ember }, { "frappeur", iron }, { "belier", iron }, { "veilleur", iron }, { "esquille", iron }, { "croc_goutte", iron }, { "salin", iron }, { "glissegivre", iron }, { "fournel", iron } };
		TileSet tiles;
		const Population list(MakeBestiary(tiles), 1);
		for (const CreatureKind& kind : list.Kinds())
		{
			if (kind.Make()->Swims() || kind.Make()->Guards() > 0.0f) continue;
			const auto known = later.find(kind.Key);
			const Gear& gear = known == later.end() ? none : known->second;
			float times = 0.0f, harms = 0.0f, worst = 0.0f;
			int won = 0;
			constexpr int kTries = 5;
			for (int attempt = 0; attempt < kTries; ++attempt)
			{
				TileSet own;
				World world(f.Blocks);
				Flatland(world, f);
				Population creatures(MakeBestiary(own), 21 + attempt);
				creatures.Appearing = false;
				Volley volley(own);
				creatures.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { volley.Throw(from, velocity, shot, true); };
				Body mine;
				Vitals prey;
				prey.Warding = gear.Warding;
				volley.Quarry = &mine;
				volley.OnWound = [&](const Shot& shot, float share, const glm::vec3& from) { prey.Blow(from, shot.Harm * share); };
				glm::vec3 me(8.5f, 10.0f, 8.5f + 8.0f);
				Creature* foe = &creatures.Add(*creatures.Find(kind.Key), { 8.5f, 10.5f, 8.5f });
				float time = 0.0f, harm = 0.0f, wait = 0.0f;
				const float dt = 1.0f / 60.0f;
				bool fell = false;
				for (; time < 120.0f && !fell; time += dt)
				{
					mine.Position = me;
					creatures.Update(world, me, &prey, 1.0f, dt);
					volley.Update(world, creatures, dt);
					harm += Vitals::kFull - prey.Vigour();
					prey = Vitals();
					prey.Warding = gear.Warding;
					if (creatures.CountOf(*creatures.Find(kind.Key)) == 0) break;
					const glm::vec3 to = foe->GetBody().Position + glm::vec3(0.0f, 0.5f * foe->GetBody().Height, 0.0f) - (me + glm::vec3(0.0f, 1.6f, 0.0f));
					const float flat = glm::length(glm::vec2(to.x, to.z)), reach = glm::length(to) - 0.5f * foe->GetBody().Width;
					if (flat > 0.01f) me += glm::vec3(to.x, 0.0f, to.z) / flat * 4.5f * dt * (reach > 2.4f ? 1.0f : reach < 1.6f ? -0.6f : 0.0f);
					me = glm::clamp(me, glm::vec3(-12.0f, 10.0f, -12.0f), glm::vec3(28.0f, 10.0f, 28.0f));
					if ((wait -= dt) > 0.0f) continue;
					if (reach < 3.6f) { fell = creatures.Strike(*foe, gear.Strength, me); wait = 0.45f; }
					else if (reach < 24.0f) { fell = creatures.Strike(*foe, gear.Strength * 0.6f, me); wait = 1.2f; }   // an arrow, one in two or so
				}
				won += time < 120.0f;
				times += time; harms += harm; worst = std::max(worst, harm);
			}
			std::printf("%-20s %-6s %5.1f s  costs %4.0f, %4.0f at worst  %d/%d\n", kind.Name.c_str(), gear.Name, times / kTries, harms / kTries, worst, won, kTries);
		}
	}

	void TestSounds()
	{
		for (std::size_t i = 0; i < kSounds; ++i)
		{
			const std::vector<float> samples = MakeSound(static_cast<Sound>(i), 16000);
			float loudest = 0.0f, sum = 0.0f;
			for (const float s : samples) { loudest = std::max(loudest, std::abs(s)); sum += s; }
			CHECK(samples.size() > 1600 && loudest > 0.5f && loudest <= 1.0f);
			CHECK(std::abs(sum / float(samples.size())) < 0.05f);
			if (static_cast<Sound>(i) >= Sound::Wind) CHECK(std::abs(samples.front() - samples.back()) < 0.35f);
			else CHECK(std::abs(samples.back()) < 0.01f);              // no click at the end
		}
	}

	void TestSling(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population creatures(MakeBestiary(tiles), 3);
		creatures.Appearing = false;
		Volley volley(tiles);
		int onCreature = 0, onWall = 0, noises = 0;
		volley.OnHit = [&](const glm::vec3&, bool creature) { ++(creature ? onCreature : onWall); };
		Player player;
		player.Heard = [&](Sound sound, const glm::vec3&) { noises += sound == Sound::Throw; };
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		player.Pitch = 0.05f;
		player.Bag().Add(*f.Items.Find("fronde"), 1);
		player.Bag().Add(*f.Items.Find("eclat_ferrane"), 3);
		Creature& target = creatures.Add(*creatures.Find("arpenteur"), { 16.5f, 10.0f, 6.5f });
		(void)target;
		PlayerIntent shoot;
		shoot.Use = true;
		int thrown = 0;
		for (int i = 0; i < 240; ++i)
		{
			player.Update(world, shoot, 1.0f / 60.0f);
			if (const Shot shot = player.TakeThrown(); shot.Harm > 0.0f) { ++thrown; volley.Throw(player.Eye(), player.Forward() * shot.Speed, shot); }
			volley.Update(world, creatures, 1.0f / 60.0f);             // the target stands still
		}
		CHECK(thrown == 3 && noises == 3 && onCreature == 3 && volley.Count() == 0);
		CHECK(player.Bag().Held().What == f.Items.Find("fronde") && player.Bag().Held().Wear == 3);
		CHECK(player.Bag().CountOf(*f.Items.Find("eclat_ferrane")) == 0);
		volley.Throw({ 5.5f, 12.0f, 5.5f }, { 0.0f, -20.0f, 0.0f }, Shot{ .Harm = 5.0f });
		for (int i = 0; i < 60; ++i) volley.Update(world, creatures, 1.0f / 60.0f);
		CHECK(onWall == 1 && volley.Count() == 0);
	}

	void TestArchery(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population creatures(MakeBestiary(tiles), 3);
		creatures.Appearing = false;
		int fell = 0, bursts = 0;
		creatures.OnDown = [&](const CreatureKind&) { ++fell; };
		Volley volley(tiles);
		volley.OnBurst = [&](const glm::vec3&, const Shot&) { ++bursts; };
		const float dt = 1.0f / 60.0f;
		const auto fly = [&](int frames) { for (int i = 0; i < frames; ++i) volley.Update(world, creatures, dt); };

		// A bow shoots when it is let go, the harder the further it was drawn.
		Player player;
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		player.Bag().Add(*f.Items.Find("arc_bois"), 1);
		player.Bag().Add(*f.Items.Find("fleche"), 5);
		PlayerIntent draw, still;
		draw.Use = true;
		const auto shoot = [&](int frames)
		{
			for (int i = 0; i < frames; ++i) player.Update(world, draw, dt);
			const bool early = player.TakeThrown().Harm > 0.0f;
			player.Update(world, still, dt);
			const Shot shot = player.TakeThrown();
			for (int i = 0; i < 30; ++i) player.Update(world, still, dt);
			return early ? Shot{ .Harm = -1.0f } : shot;
		};
		const Shot weak = shoot(20), full = shoot(80);
		CHECK(weak.Harm > 0.0f && full.Harm > weak.Harm * 1.4f && full.Speed > weak.Speed + 10.0f);
		CHECK(shoot(3).Harm == 0.0f && player.Bag().CountOf(*f.Items.Find("fleche")) == 3);
		CHECK(player.Bag().Held().Wear == 2);
		for (int i = 0; i < 60; ++i) player.Update(world, draw, dt);
		player.Bag().Select(1);                                       // put away: nothing leaves
		player.Update(world, still, dt);
		CHECK(player.TakeThrown().Harm == 0.0f && player.Drawn() == 0.0f);
		player.Bag().Select(0);
		player.Bag().Take(*f.Items.Find("fleche"), 3);
		CHECK(shoot(60).Harm == 0.0f && player.TakeTold() == "No arrows left");

		// An arrow stays in the wall, falls when it is dug out, and is found again.
		for (int y = 10; y < 14; ++y) world.SetBlock({ 5, y, 5 }, f.Blocks.Find("schiste"));
		volley.Throw({ 5.5f, 12.5f, 9.5f }, { 0.0f, 0.0f, -30.0f }, full);
		fly(60);
		CHECK(volley.Stuck() == 1 && volley.Count() == 0 && volley.Collect({ 5.5f, 10.0f, 12.0f }, 2.0f).empty());
		world.Break({ 5, 12, 5 });
		fly(90);
		CHECK(volley.Stuck() == 1);
		const std::vector<std::string> found = volley.Collect({ 5.5f, 10.9f, 6.5f }, 1.9f);
		CHECK(found.size() == 1 && found[0] == "fleche" && volley.Stuck() == 0);

		// Fire goes on hurting, frost slows, neither touches the great ones or the people.
		const CreatureKind& kind = *creatures.Find("arpenteur");
		Creature& burning = creatures.Add(kind, { 20.5f, 10.0f, 20.5f });
		burning.Afflict(60.0f, 0.0f);
		CHECK(burning.Burning());
		for (int i = 0; i < 60 * 30 && fell == 0; ++i) creatures.Update(world, { 16.5f, 10.0f, 16.5f }, nullptr, 0.0f, dt);
		CHECK(fell == 1 && creatures.Count() == 0);
		Creature& numb = creatures.Add(kind, { 20.5f, 10.0f, 20.5f });
		numb.Afflict(5.0f, 0.0f);
		numb.Afflict(0.0f, 5.0f);
		CHECK(numb.Numb() && !numb.Burning());
		Creature& great = creatures.Add(*creatures.Find("morterrain"), { 28.5f, 10.0f, 28.5f });
		great.Afflict(5.0f, 5.0f);
		CHECK(!great.Burning() && !great.Numb());
		creatures.Dismiss(*creatures.Find("morterrain"));
		creatures.Dismiss(kind);

		// It goes through as many as it says, and never hits a friend.
		int hits = 0;
		volley.OnHit = [&](const glm::vec3&, bool creature) { hits += creature; };
		for (int i = 0; i < 4; ++i) creatures.Add(kind, { 16.5f, 10.0f, 14.5f - 2.5f * float(i) });
		volley.Throw({ 16.5f, 10.5f, 18.0f }, { 0.0f, 0.0f, -34.0f }, Shot{ .Harm = 0.5f, .Weight = 0.0f, .Pierce = 2 });
		fly(60);
		CHECK(hits == 3);
		creatures.Dismiss(kind);
		creatures.Add(kind, { 16.5f, 10.0f, 12.5f }).Befriend();
		volley.Throw({ 16.5f, 10.5f, 18.0f }, { 0.0f, 0.0f, -34.0f }, Shot{ .Harm = 0.5f, .Weight = 0.0f });
		fly(60);
		CHECK(hits == 3);
		volley.Throw({ 24.5f, 13.0f, 24.5f }, { 0.0f, -10.0f, 0.0f }, Shot{ .Harm = 5.0f, .Burst = 2.5f });
		fly(360);
		CHECK(bursts == 1 && volley.Count() == 0);

		// A staff takes warmth, and refuses when there is too little.
		Player mage;
		mage.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		mage.Bag().Add(*f.Items.Find("baton_ardent"), 1);
		mage.Update(world, draw, dt);
		CHECK(mage.TakeThrown().Burst > 0.0f && std::abs(mage.Health().Warmth() - 93.0f) < 0.1f);
		mage.Health().Restore(100.0f, 8.0f);
		for (int i = 0; i < 120; ++i) mage.Update(world, i % 2 ? draw : still, dt);
		CHECK(mage.TakeThrown().Harm == 0.0f && mage.TakeTold() == "Too cold for that");
	}

	void TestCasters(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population creatures(MakeBestiary(tiles), 11);
		creatures.Appearing = false;
		Volley volley(tiles);
		creatures.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { volley.Throw(from, velocity, shot, true); };
		Body target;
		Vitals prey;
		volley.Quarry = &target;
		int wounds = 0;
		volley.OnWound = [&](const Shot& shot, float share, const glm::vec3&) { ++wounds; prey.Hurt(shot.Harm * share); };
		const float dt = 1.0f / 60.0f;
		const auto step = [&](const glm::vec3& at) { target.Position = at; creatures.Update(world, at, &prey, 1.0f, dt); volley.Update(world, creatures, dt); };
		Random dice(4);
		for (const char* key : { "crachesilex", "marmitard", "feu_de_givre" })
		{
			const CreatureKind& kind = *creatures.Find(key);
			CHECK(kind.Hostile && f.Items.Find(kind.Make()->Leaves(dice).Item));
			std::vector<BodyPart> parts;
			kind.Make()->Build(parts);
			CHECK(parts.size() >= 5 && parts.size() <= 24);

			// Whoever stands is hit, whoever keeps moving across is missed most of the time.
			Creature& who = creatures.Add(kind, { 16.5f, 10.0f, 27.0f });
			wounds = 0;
			for (int i = 0; i < 60 * 12; ++i) step({ 16.5f, 10.0f, 16.5f });
			const int still = wounds;
			CHECK(still >= 2);
			CHECK(glm::length(who.GetBody().Position - target.Position) > 3.5f);   // it keeps away
			wounds = 0;
			for (int i = 0; i < 60 * 12; ++i) step({ 16.5f + 6.0f * std::sin(float(i) * dt * 0.8f), 10.0f, 16.5f + 3.0f * std::cos(float(i) * dt * 0.8f) });
			std::printf("%s: %d hits on who stands, %d on who moves\n", key, still, wounds);
			CHECK(wounds < still);
			// Not through a wall, nor at who flies.
			creatures.Dismiss(kind);
			volley.Clear();
		}
		for (int x = 0; x < 32; ++x) for (int y = 10; y < 16; ++y) world.SetBlock({ x, y, 20 }, f.Blocks.Find("schiste"));
		creatures.Add(*creatures.Find("crachesilex"), { 16.5f, 10.0f, 27.0f });
		wounds = 0;
		for (int i = 0; i < 60 * 8; ++i) step({ 16.5f, 10.0f, 16.5f });
		CHECK(wounds == 0);
		creatures.Clear();
		volley.Clear();

		// Struck in time, a shot goes back where one looks, and hits who threw it.
		int fell = 0;
		creatures.OnDown = [&](const CreatureKind&) { ++fell; };
		creatures.Add(*creatures.Find("crachesilex"), { 16.5f, 10.0f, 6.5f });
		const glm::vec3 eye(16.5f, 11.6f, 16.5f), ahead = glm::normalize(glm::vec3(0.0f, -0.05f, -1.0f));
		volley.Throw({ 16.5f, 11.5f, 14.0f }, { 0.0f, 0.0f, 10.0f }, Shot{ .Harm = 12.0f, .Weight = 0.0f }, true);
		CHECK(!volley.Return(eye, -ahead, 3.4f, 1.0f) && volley.Return(eye, ahead, 3.4f, 1.0f) && !volley.Return(eye, ahead, 3.4f, 1.0f));
		wounds = 0;
		target.Position = { 16.5f, 10.0f, 16.5f };
		for (int i = 0; i < 120; ++i) volley.Update(world, creatures, dt);
		CHECK(fell == 1 && wounds == 0);
	}

	void TestWaningCrown(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		const float dt = 1.0f / 60.0f;
		// Someone who strikes back what is golden, or someone who only shoots.
		const auto fight = [&](bool returns, float most, float& left, int& wounds)
		{
			Population creatures(MakeBestiary(tiles), 21);
			creatures.Appearing = false;
			Volley volley(tiles);
			creatures.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { volley.Throw(from, velocity, shot, true); };
			Drop fell;
			creatures.OnFell = [&](const Drop& drop) { fell = drop; };
			Body me;
			me.Position = { 14.5f, 10.0f, 14.5f };
			volley.Quarry = &me;
			Vitals prey;
			wounds = 0;
			volley.OnWound = [&](const Shot&, float, const glm::vec3&) { ++wounds; };
			const CreatureKind& kind = *creatures.Find("couronne");
			Creature& boss = creatures.Add(kind, { 14.5f, 13.0f, 24.5f });
			float time = 0.0f, nearest = 100.0f;
			for (int i = 0; time < most && fell.Item.empty(); ++i, time += dt)
			{
				creatures.Update(world, me.Position, &prey, 1.0f, dt);
				volley.Update(world, creatures, dt);
				if (!creatures.Great()) break;
				const glm::vec3 eye = me.Position + glm::vec3(0.0f, 1.6f, 0.0f), aim = glm::normalize(boss.GetBody().Position + glm::vec3(0.0f, 1.2f, 0.0f) - eye);
				if (i > 120) nearest = std::min(nearest, glm::length(boss.GetBody().Position - me.Position));
				if (returns) volley.Return(eye, aim, 3.4f, 1.0f);
				const bool down = boss.GetBody().OnGround();
				if (i % 24 == 0) { if (returns && down) creatures.Strike(boss, 12.0f, eye); else if (!returns) creatures.Strike(boss, 12.0f, eye); }
			}
			left = creatures.Great() ? boss.Greatness() : 0.0f;
			if (!returns) CHECK(nearest > 4.0f);
			else CHECK(fell.Item == "eclat_couronne" && fell.Count >= 6);
			return time;
		};
		float left = 1.0f;
		int wounds = 0;
		const float time = fight(true, 240.0f, left, wounds);
		std::printf("the Waning Crown: beaten in %.0f s, struck %d times\n", time, wounds);
		CHECK(left == 0.0f && time > 25.0f && time < 200.0f);
		fight(false, 60.0f, left, wounds);
		std::printf("only blows for 60 s: %.2f left, struck %d times\n", left, wounds);
		CHECK(left > 0.5f && wounds > 10);
		std::vector<BodyPart> parts;
		Population(MakeBestiary(tiles), 1).Find("couronne")->Make()->Build(parts);
		CHECK(parts.size() >= 20 && parts.size() <= 60);
	}

	void TestFriends(const Fixture& f)
	{
		Bond tie;
		CHECK(tie.Rank() == 0);
		tie.Deeds = Bond::Needed(3);
		CHECK(tie.Rank() == 3 && tie.Bite() > Bond().Bite());
		tie.Deeds = 100000;
		CHECK(tie.Rank() == Bond::kHighest);

		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		int fell = 0, ranks = 0;
		population.OnFell = [&](const Drop&) { ++fell; };
		population.OnRank = [&](const Creature&, const CreatureKind&) { ++ranks; };
		const glm::vec3 stand(16.5f, 10.0f, 16.5f);
		const auto run = [&](const glm::vec3& player, float seconds) { for (int i = 0; i < int(seconds * 60.0f); ++i) population.Update(world, player, nullptr, 1.0f, 1.0f / 60.0f); };
		const auto far = [](const Creature& who, const glm::vec3& at) { return glm::length(glm::vec2(who.GetBody().Position.x - at.x, who.GetBody().Position.z - at.z)); };
		Creature& friendly = population.Add(*population.Find("feuilletin"), { 14.5f, 10.0f, 16.5f });
		friendly.Befriend();

		// It fights those of the night by itself, and learns.
		population.Add(*population.Find("grisou"), { 20.5f, 10.0f, 16.5f });
		run(stand, 25.0f);
		CHECK(fell == 1 && friendly.Tie.Deeds > 3);
		// A peaceful one is left alone, until the player strikes it.
		Creature& calm = population.Add(*population.Find("arpenteur"), { 19.5f, 10.0f, 16.5f });
		const int before = friendly.Tie.Deeds;
		run(stand, 4.0f);
		CHECK(friendly.Tie.Deeds == before);
		population.Mark(calm);
		run(stand, 5.0f);
		CHECK(friendly.Tie.Deeds > before);
		for (int i = 0; i < 400 && fell < 2; ++i) run(calm.GetBody().Position, 0.1f);   // the player goes after it
		std::printf("%d fell, %d ranks, %d deeds\n", fell, ranks, friendly.Tie.Deeds);
		CHECK(fell == 2 && ranks > 0);
		// Orders.
		friendly.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		friendly.Tie.Does = Bond::Order::Wait;
		friendly.Tie.Post = { 8.5f, 10.0f, 8.5f };
		run({ 26.5f, 10.0f, 26.5f }, 8.0f);
		CHECK(far(friendly, friendly.Tie.Post) < 1.6f);
		population.Add(*population.Find("grisou"), { 11.5f, 10.0f, 8.5f });
		const int waited = friendly.Tie.Deeds;
		run({ 26.5f, 10.0f, 26.5f }, 3.0f);
		CHECK(friendly.Tie.Deeds == waited);
		friendly.Tie.Does = Bond::Order::Guard;
		run({ 26.5f, 10.0f, 26.5f }, 5.0f);
		CHECK(friendly.Tie.Deeds > waited && far(friendly, friendly.Tie.Post) < 18.0f);
		// Left in the other world, it is neither seen nor aimed at; called back, it is there.
		std::vector<BodyPart> parts;
		population.Clear();
		friendly.Tie.Realm = 1;
		population.Build(world, stand, 100.0f, parts);
		CHECK(parts.empty());
		friendly.Tie.Does = Bond::Order::Follow;
		population.Gather(world, stand, true);
		population.Build(world, stand, 100.0f, parts);
		CHECK(!parts.empty() && far(friendly, stand) < 4.0f);
	}

	void TestHerds(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		const glm::ivec3 at(16, 10, 16), box(19, 10, 16);
		const glm::vec3 near(16.5f, 10.0f, 20.5f), away(200.5f, 10.0f, 20.5f);
		world.SetBlock(at, f.Blocks.Find("mangeoire"));
		world.SetBlock(box, f.Blocks.Find("rangement"));
		Inventory trough, chest;
		const Item& flower = *f.Items.Find("clochelume");
		const Item& gift = *f.Items.Find("feuillet");
		int born = 0;
		Herds herds;
		herds.TroughAt = [&](const glm::ivec3& there) { return there == at ? &trough : nullptr; };
		herds.ChestAt = [&](const glm::ivec3& there) { return there == box ? &chest : nullptr; };
		herds.OnBorn = [&](const std::string&) { ++born; };
		herds.Notice(at);
		const CreatureKind& kind = *population.Find("feuilletin");
		const auto run = [&](const glm::vec3& player, int seconds) { for (int i = 0; i < seconds; ++i) { herds.Update(world, population, f.Items, player, 1.0f); for (int k = 0; k < 6; ++k) population.Update(world, player, nullptr, 0.0f, 1.0f / 60.0f); } };
		population.Add(kind, { 13.5f, 10.0f, 16.5f });
		population.Add(kind, { 13.5f, 10.0f, 14.5f });
		population.Add(*population.Find("arpenteur"), { 21.5f, 10.0f, 12.5f });
		run(near, 5);
		CHECK(herds.Heads(at) == 0);                                   // an empty trough draws nobody
		trough.Add(flower, 40);
		run(near, 3);
		CHECK(herds.Heads(at) == 2 && trough.CountOf(flower) == 38 && population.CountOf(kind) == 0);   // each its own food
		run(near, 100);
		CHECK(chest.CountOf(gift) == 2 && born == 0);
		run(near, 160);
		CHECK(born == 1 && herds.Heads(at) == 3 && herds.Young(at) == 1);
		float smallest = 1.0f;
		population.EachOne([&](Creature& who, const CreatureKind&) { smallest = std::min(smallest, who.Growth); CHECK(who.Kept == 0 || glm::length(who.GetBody().Position - glm::vec3(at)) < 14.0f); });
		CHECK(smallest < 0.3f);
		// Away, they are put away; back, they are there again. The same from a save.
		run(away, 3);
		std::size_t about = 0;
		population.EachOne([&](Creature& who, const CreatureKind&) { about += who.Kept != 0; });
		CHECK(about == 0 && herds.Heads(at) == 3);
		const std::string text = herds.Save(population);
		herds.Load(text);
		CHECK(herds.Save(population) == text && herds.Heads(at) == 3 && herds.Young(at) == 1);
		run(near, 3);
		population.EachOne([&](Creature& who, const CreatureKind&) { about += who.Kept != 0; });
		CHECK(about == 3);
		run(near, 320);
		CHECK(herds.Young(at) < herds.Heads(at) && herds.Heads(at) >= 4);
		run(near, 1500);
		CHECK(herds.Heads(at) <= Herds::kMost && trough.CountOf(flower) == 0);
		// Hungry, they give nothing more.
		run(near, 200);
		const int given = chest.CountOf(gift);
		run(near, 200);
		CHECK(chest.CountOf(gift) == given);
		// One that falls is gone; one that is tamed goes; without the trough they are free.
		const int heads = herds.Heads(at);
		Creature* first = nullptr;
		Creature* second = nullptr;
		population.EachOne([&](Creature& who, const CreatureKind&) { if (who.Kept) { if (!first) first = &who; else if (!second) second = &who; } });
		CHECK(first && second);
		if (first && second)
		{
			second->Befriend();
			population.Strike(*first, 1000.0f, near);
			run(near, 3);
			CHECK(herds.Heads(at) == heads - 2 && population.Friends() == 1 && second->Kept == 0 && !second->Tie.Posted());
		}
		world.SetBlock(at, kAir);
		run(near, 2);
		about = 0;
		population.EachOne([&](Creature& who, const CreatureKind&) { about += who.Kept != 0; });
		CHECK(about == 0 && herds.Heads(at) == 0);

		// Friends of the sea fight there.
		for (int y = 10; y <= 16; ++y) for (int z = 3; z <= 29; ++z) for (int x = 3; x <= 29; ++x) world.SetBlock({ x, y, z }, f.Blocks.Find(x == 3 || z == 3 || x == 29 || z == 29 ? "schiste" : "eau"));
		for (const char* key : { "dos_mousse", "longue_anguille", "grande_voile" })
		{
			Population sea(MakeBestiary(tiles), 9);
			sea.Appearing = false;
			int fell = 0;
			sea.OnFell = [&](const Drop&) { ++fell; };
			Creature& who = sea.Add(*sea.Find(key), { 14.5f, 12.0f, 16.5f });
			who.Befriend();
			sea.Add(*sea.Find("machoire"), { 20.5f, 11.0f, 16.5f });
			for (int i = 0; i < 40 * 60 && !fell; ++i) sea.Update(world, { 16.5f, 12.0f, 16.5f }, nullptr, 0.0f, 1.0f / 60.0f);
			std::printf("%s: %d fell, %d deeds\n", key, fell, who.Tie.Deeds);
			CHECK(fell == 1 && who.GetBody().InFluid());
		}
	}

	// A number for some land, that does not depend on the order of the blocks. The look of the minerals is left out:
	// it changes nothing one has built.
	std::uint64_t SumOfLand(const Fixture& f, const WorldGenerator& land, int from)
	{
		std::vector<std::uint32_t> names(f.Blocks.Count());
		for (std::size_t id = 0; id < names.size(); ++id)
		{
			const Block& block = f.Blocks.Get(BlockId(id));
			std::uint32_t sum = 2166136261u;
			for (const char letter : block.Key()) sum = (sum ^ std::uint8_t(letter)) * 16777619u;
			names[id] = (sum & ~1u) | std::uint32_t(dynamic_cast<const OreBlock*>(&block) != nullptr);
		}
		std::uint64_t sum = 1469598103934665603ull;
		for (int i = 0; i < 16; ++i)
		{
			const ColumnData column = land.Generate({ from + (i * 7) % 39 - 19, (i * 11) % 37 - 18 });
			for (int s = 0; s < kSectionsHigh; ++s)
			{
				if (column.Blocks[std::size_t(s)] == EmptySection()) continue;
				const SectionBlocks& cells = *column.Blocks[std::size_t(s)];
				for (std::size_t cell = 0; cell < kSectionVolume; ++cell)
					if (const BlockId id = cells.Ids[cell]; id != kAir) sum = (sum ^ (std::uint64_t(names[id]) << 32 | std::uint64_t(s) << 24 | cell << 4 | (names[id] & 1u ? 0u : cells.Meta[cell]))) * 1099511628211ull;
			}
		}
		return sum;
	}

	// A world keeps the land it was made with, whatever is added to the new ones: these numbers never change.
	void TestOldLands(const Fixture& f)
	{
		const auto same = [&](const WorldGenerator& land, const char* what, int from, std::uint64_t known)
		{
			const std::uint64_t sum = SumOfLand(f, land, from);
			if (sum != known) std::printf("%s at %d: %llu\n", what, from, static_cast<unsigned long long>(sum));
			CHECK(sum == known);
		};
		same(TerraceGenerator(f.Blocks, 42, 1), "edition 1", 0, 12244980152313351128ull);
		same(TerraceGenerator(f.Blocks, 42, 3), "edition 3", 30, 7558508702213686803ull);
		same(TerraceGenerator(f.Blocks, 42, 6), "edition 6", 0, 3104656711208592898ull);
		same(TerraceGenerator(f.Blocks, 7, 6), "edition 6 b", 60, 16023330803663161344ull);
		same(TerraceGenerator(f.Blocks, 7, 7), "edition 7", -20, 11359423089707728744ull);
		same(TerraceGenerator(f.Blocks, 42, 7), "edition 7 b", -10, 13758249069893743752ull);
		same(TerraceGenerator(f.Blocks, 7, 8), "edition 8", -20, 14403965962341498990ull);
		same(TerraceGenerator(f.Blocks, 42, 8), "edition 8 b", 0, 11044277018278491172ull);
		same(FoldGenerator(f.Blocks, 42), "above", 0, 3923988802369326609ull);
		same(KilnGenerator(f.Blocks, 42), "below", 0, 14170546284968632267ull);
	}

	// What was written when the worlds were 128 high, four sections in a file, is still read.
	void TestLowerSaves(const Fixture& f)
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_lower";
		std::filesystem::remove_all(folder);
		{
			FileWorldStorage storage(folder, f.Blocks);
			ColumnBuilder out({ 3, -2 });
			out.Set(5, 40, 6, f.Blocks.Find("planches"));
			out.Set(7, 127, 8, f.Blocks.Find("lamellier"), 2);
			for (int z = 0; z < kSectionSize; ++z) for (int x = 0; x < kSectionSize; ++x) for (int y = 10; y < 14; ++y) out.Set(x, y, z, f.Blocks.Find(y < 12 ? "ocrelle" : "bleuargile"));
			for (int x = 4; x < 7; ++x) for (int y = 11; y < 13; ++y) out.Set(x, y, 9, f.Blocks.Find("ferrane"));   // as it was: nothing says in which rock
			storage.Save({ 3, -2 }, out.Finish());
			std::filesystem::path file;
			for (const auto& entry : std::filesystem::directory_iterator(folder)) if (entry.path().extension() == ".strate") file = entry.path();
			CHECK(!file.empty());
			std::filesystem::resize_file(file, std::filesystem::file_size(file) - std::uintmax_t(kSectionsHigh - 4));   // a byte for each empty section over them
			{
				std::fstream first(file, std::ios::binary | std::ios::in | std::ios::out);
				first.write("STR1", 4);
			}
			const auto back = storage.Load({ 3, -2 });
			CHECK(back.has_value());
			if (back)
			{
				CHECK(back->Blocks[1]->Ids[std::size_t(CellIndex(5, 8, 6))] == f.Blocks.Find("planches"));
				CHECK(back->Blocks[3]->Ids[std::size_t(CellIndex(7, 31, 8))] == f.Blocks.Find("lamellier") && back->Blocks[3]->Meta[std::size_t(CellIndex(7, 31, 8))] == 2);
				for (std::size_t s = 4; s < kSectionsHigh; ++s) CHECK(back->Blocks[s] == EmptySection());
				const auto& iron = dynamic_cast<const OreBlock&>(f.Blocks.Get(f.Blocks.Find("ferrane")));
				for (int x = 4; x < 7; ++x) for (int y = 11; y < 13; ++y) CHECK(iron.Rocks()[back->Blocks[0]->Meta[std::size_t(CellIndex(x, y, 9))]] == (y < 12 ? "ocrelle" : "bleuargile"));
			}
		}
		std::filesystem::remove_all(folder);
	}

	void TestOres(const Fixture& f)
	{
		// Each mineral has a look of its own in each rock, and the land gives it the one of the rock around it.
		const auto look = [&](const WorldGenerator& land, int columns, std::initializer_list<const char*> keys)
		{
			std::unordered_map<BlockId, std::array<int, 16>> seen;
			int right = 0, wrong = 0;
			for (int i = 0; i < columns; ++i)
			{
				const ColumnData column = land.Generate({ (i * 7) % 39 - 19, (i * 11) % 37 - 18 });
				const auto at = [&](int x, int y, int z) { return column.Blocks[std::size_t(y >> kSectionBits)]->Ids[std::size_t(CellIndex(x, y & kSectionMask, z))]; };
				for (int y = 4; y < kWorldHeight - 1; ++y) for (int z = 1; z < kSectionSize - 1; ++z) for (int x = 1; x < kSectionSize - 1; ++x)
				{
					const auto* ore = dynamic_cast<const OreBlock*>(&f.Blocks.Get(at(x, y, z)));
					if (!ore) continue;
					const std::uint8_t meta = column.Blocks[std::size_t(y >> kSectionBits)]->Meta[std::size_t(CellIndex(x, y & kSectionMask, z))];
					if (meta >= ore->Rocks().size()) { ++wrong; continue; }
					++seen[ore->Id()][meta];
					for (const glm::ivec3 step : { glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 0, 1), glm::ivec3(0, 0, -1) })
					{
						const std::string& rock = f.Blocks.Get(at(x + step.x, y, z + step.z)).Key();
						if (std::find(ore->Rocks().begin(), ore->Rocks().end(), rock) != ore->Rocks().end()) (rock == ore->Rocks()[meta] ? right : wrong)++;
					}
				}
			}
			std::printf("ores: %d beside their own rock, %d beside another\n", right, wrong);
			CHECK(right > 200 && right > wrong * 8);
			for (const char* key : keys)
			{
				const auto& ore = dynamic_cast<const OreBlock&>(f.Blocks.Get(f.Blocks.Find(key)));
				int looks = 0;
				for (std::size_t rock = 0; rock < ore.Rocks().size(); ++rock) looks += seen[ore.Id()][rock] > 0;
				CHECK(looks >= 2);
			}
		};
		look(TerraceGenerator(f.Blocks, 42), 40, { "braisite", "verdine", "ferrane", "luminelle" });
		look(FoldGenerator(f.Blocks, 42), 20, { "aurine" });
		look(KilnGenerator(f.Blocks, 42), 20, { "cobalt" });
		for (const char* key : { "braisite", "verdine", "ferrane", "luminelle", "aurine", "cobalt" })
		{
			const auto& ore = dynamic_cast<const OreBlock&>(f.Blocks.Get(f.Blocks.Find(key)));
			std::set<std::uint16_t> looks;
			for (std::size_t rock = 0; rock < ore.Rocks().size(); ++rock)
			{
				CHECK(f.Blocks.Find(ore.Rocks()[rock]) != kAir);
				CHECK(ore.MetaIn(f.Blocks.Get(f.Blocks.Find(ore.Rocks()[rock]))) == rock);
				looks.insert(ore.FaceTile(0, std::uint8_t(rock)));
			}
			CHECK(looks.size() == ore.Rocks().size());
			CHECK(ore.FaceTile(0, 200) == ore.FaceTile(0, 0));
		}
		std::printf("%d tiles of 256\n", int(f.Tiles.Count()));
	}

	void TestHollows(const Fixture& f)
	{
		const TerraceGenerator now(f.Blocks, 42), before(f.Blocks, 42, 4);
		int caps = 0, crystals = 0, bones = 0, whole = 0, lived = 0, old = 0, leaks = 0, thin = 0, made = 0;
		for (int sz = -5; sz <= 5; ++sz) for (int sx = -5; sx <= 5; ++sx)
		{
			old += before.HollowIn(sx, sz).has_value();
			const auto hollow = now.HollowIn(sx, sz);
			if (!hollow) continue;
			const bool great = hollow->What == Hollow::Kind::Bones;
			(great ? bones : hollow->What == Hollow::Kind::Caps ? caps : crystals)++;
			if (great ? bones > 5 : made++ >= 8) continue;
			// Whole, with the columns around it.
			World world(f.Blocks);
			const ColumnPos middle = ColumnPos::Of(hollow->Middle.x, hollow->Middle.z);
			for (int z = middle.Z - 2; z <= middle.Z + 2; ++z) for (int x = middle.X - 2; x <= middle.X + 2; ++x) { Column& column = world.Add({ x, z }); column.Data = now.Generate({ x, z }); column.Generated = true; }
			int air = 0, water = 0, lit = 0, bone = 0, caches = 0;
			for (int z = -22; z <= 22; ++z) for (int x = -22; x <= 22; ++x)
			{
				const glm::ivec3 at = hollow->Middle + glm::ivec3(x, 0, z);
				const int ground = now.GroundHeight(at.x, at.z);
				for (int y = 5; y < 45; ++y)
				{
					const glm::ivec3 there(at.x, y, at.z);
					const BlockTraits& traits = world.TraitsAt(there);
					air += world.GetBlock(there) == kAir;
					lit += traits.LightEmitted > 0;
					if (great) { bone += world.BlockAt(there).Key() == "os_geant"; caches += world.BlockAt(there).Key() == "cache"; }
					if (!traits.Fluid || y > ground - 7 || (world.GetMeta(there) & FluidBlock::kFalling)) continue;   // a drowned well has a fall
					++water;
					for (const glm::ivec3 step : { glm::ivec3(0, -1, 0), glm::ivec3(1, 0, 0), glm::ivec3(-1, 0, 0), glm::ivec3(0, 0, 1), glm::ivec3(0, 0, -1) })
						if (world.GetBlock(there + step) == kAir && ++leaks <= 5) std::printf("a leak at %d %d %d, %d from the middle\n", there.x, there.y, there.z, int(glm::length(glm::vec2(float(x), float(z)))));
				}
				if (x * x + z * z < 100) for (int y = ground - 5; y < ground; ++y) thin += f.Blocks.Traits(world.GetBlock({ at.x, y, at.z })).LightEmitted > 0 && world.BlockAt({ at.x, y, at.z }).Key() == "grand_chapeau";
			}
			std::printf("%s at %d %d %d: %d air, %d water, %d lit, %d of bone, %d chests\n", great ? "bones" : hollow->What == Hollow::Kind::Caps ? "caps" : "crystals", hollow->Middle.x, hollow->Middle.y, hollow->Middle.z, air, water, lit, bone, caches);
			if (great)
			{
				CHECK(bone > 90);
				whole += caches == 1;
				// Who comes near finds those who live there.
				for (auto& [where, column] : world.Columns()) column.Data.Light.fill(UniformLight(false));   // no day down there
				TileSet paint;
				Population around(MakeBestiary(paint), 21);
				const glm::vec3 near = glm::vec3(hollow->Middle) + glm::vec3(-24.0f, 0.0f, 0.0f);
				for (int i = 0; i < 1200; ++i) around.Update(world, near, nullptr, 0.0f, 0.05f);   // a minute
				const int newts = around.CountOf(*around.Find("ambrin")), pickers = around.CountOf(*around.Find("ronge_os"));
				std::printf("  after a minute: %d newts, %d pickers\n", newts, pickers);
				lived += newts > 0 && pickers > 0;
			}
			CHECK(air > 1500 && lit > 20);
		}
		std::printf("hollows: %d of caps, %d of crystals, %d of bones (%d with their chest), %d leaks\n", caps, crystals, bones, whole, leaks);
		CHECK(bones > 3 && whole >= 4 && lived >= 4);
		// Older lands keep the rooms they had.
		const TerraceGenerator last(f.Blocks, 42, 8);
		for (int sz = -5; sz <= 5; ++sz) for (int sx = -5; sx <= 5; ++sx)
		{
			const auto then = last.HollowIn(sx, sz), here = now.HollowIn(sx, sz);
			CHECK(then.has_value() == here.has_value() && (!then || (then->What != Hollow::Kind::Bones && then->Middle == here->Middle && (here->What == Hollow::Kind::Bones || here->What == then->What))));
		}
		CHECK(caps > 3 && crystals > 3 && old == 0 && leaks == 0 && thin == 0);

		// The Dripfang goes up, waits, falls on who goes by; the others live.
		World world(f.Blocks);
		Flatland(world, f);
		for (int z = 4; z <= 28; ++z) for (int x = 4; x <= 28; ++x) world.SetBlock({ x, 18, z }, f.Blocks.Find("schiste"));
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		Vitals vitals;
		Creature& drip = population.Add(*population.Find("croc_goutte"), { 16.5f, 10.0f, 16.5f });
		const auto run = [&](const glm::vec3& player, int frames) { for (int i = 0; i < frames; ++i) population.Update(world, player, &vitals, 0.0f, 1.0f / 60.0f); };
		run({ 26.5f, 10.0f, 26.5f }, 240);
		CHECK(drip.GetBody().Position.y > 16.8f && vitals.Vigour() == 100.0f);
		run({ 16.9f, 10.0f, 16.5f }, 120);
		CHECK(drip.GetBody().Position.y < 14.0f && vitals.Vigour() < 90.0f && vitals.Vigour() > 50.0f);
		run({ 27.5f, 40.0f, 27.5f }, 60 * 14);
		CHECK(drip.GetBody().Position.y > 16.8f);                      // back up
		Random dice(5);
		for (const char* key : { "aile_creux", "dos_gemme", "ambrin" })
		{
			Creature& who = population.Add(*population.Find(key), { 10.5f, 12.0f, 10.5f });
			run({ 26.5f, 10.0f, 26.5f }, 900);
			CHECK(who.GetBody().Position.y > 9.5f && who.GetBody().Position.y < 18.0f && f.Items.Find(who.Leaves(dice).Item));
		}
		// The Bonepicker is one more bone until one comes near; then it warns, and runs.
		{
			Population among(MakeBestiary(tiles), 11);
			among.Appearing = false;
			Vitals prey;
			Creature& picker = among.Add(*among.Find("ronge_os"), { 16.5f, 10.0f, 16.5f });
			const auto wait = [&](const glm::vec3& player, int frames) { for (int i = 0; i < frames; ++i) among.Update(world, player, &prey, 0.0f, 1.0f / 60.0f); };
			wait({ 26.5f, 10.0f, 16.5f }, 300);
			std::vector<BodyPart> asleep, awake;
			picker.Build(asleep);
			CHECK(prey.Vigour() == 100.0f && glm::length(picker.GetBody().Position - glm::vec3(16.5f, 10.0f, 16.5f)) < 0.3f);
			wait({ 20.0f, 10.0f, 16.5f }, 60);
			picker.Build(awake);
			CHECK(awake.size() > asleep.size() && prey.Vigour() == 100.0f);
			wait({ 20.0f, 10.0f, 16.5f }, 600);
			CHECK(prey.Vigour() < 95.0f && prey.Vigour() > 20.0f);
			// They only come where the dust of the great bones is.
			static const std::string meadow = "Aigue Meadow";
			for (const char* key : { "ambrin", "ronge_os" })
			{
				const CreatureKind& kind = *among.Find(key);
				const Place there{ meadow, 0.0f, 0.4f, 0.0f, false, 20.0f, "sable_os" }, other{ meadow, 0.0f, 0.4f, 0.0f, false, 20.0f, "nuitee" }, open{ meadow, 0.0f, 0.4f, 1.0f, false, 60.0f, "sable_os" };
				CHECK(kind.Likes(there) && !kind.Likes(other) && !kind.Likes(open));
			}
		}
	}

	void TestDungeons(const Fixture& f)
	{
		const TerraceGenerator now(f.Blocks, 42), before(f.Blocks, 42, 5);
		int count = 0, old = 0, whole = 0;
		for (int sz = -3; sz <= 2; ++sz) for (int sx = -3; sx <= 2; ++sx)
		{
			old += before.DungeonIn(sx, sz).has_value();
			const auto dungeon = now.DungeonIn(sx, sz);
			if (!dungeon || ++count > 5) continue;
			World world(f.Blocks);
			const ColumnPos first = ColumnPos::Of(dungeon->Corner.x - 2, dungeon->Corner.z - 2), last = ColumnPos::Of(dungeon->Corner.x + Dungeon::kSize + 2, dungeon->Corner.z + Dungeon::kSize + 2);
			for (int z = first.Z; z <= last.Z; ++z) for (int x = first.X; x <= last.X; ++x) { Column& column = world.Add({ x, z }); column.Data = now.Generate({ x, z }); column.Generated = true; }
			// From the light: where can one go?
			const auto reach = [&](bool unlocked, int& keys, int& hoards)
			{
				const glm::ivec3 stair = dungeon->MiddleOf(dungeon->Entry);
				std::vector<glm::ivec3> left{ { stair.x - 2, dungeon->Ground + 1, stair.z } };
				std::set<std::array<int, 3>> seen;
				keys = hoards = 0;
				while (!left.empty())
				{
					const glm::ivec3 at = left.back();
					left.pop_back();
					if (!dungeon->Covers(at.x, at.z, 0) || at.y > dungeon->Ground + 2 || at.y < dungeon->Corner.y || !seen.insert({ at.x, at.y, at.z }).second) continue;
					const std::string& key = world.BlockAt(at).Key();
					keys += key == "coffre_cle";
					hoards += key == "tresor";
					if (world.TraitsAt(at).Solid && !(unlocked && key == "porte_scellee")) continue;
					for (int face = 0; face < kFaces; ++face) left.push_back(at + FaceNormal(face));
				}
			};
			int keys = 0, hoards = 0, keysAfter = 0, hoardsAfter = 0;
			reach(false, keys, hoards);
			reach(true, keysAfter, hoardsAfter);
			std::printf("dungeon at %d %d %d, under %d: %d key, %d then %d chest\n", dungeon->MiddleOf(dungeon->Entry).x, dungeon->Corner.y, dungeon->MiddleOf(dungeon->Entry).z, dungeon->Ground, keys, hoards, hoardsAfter);
			whole += keys == 1 && hoards == 0 && hoardsAfter == 1;
		}
		std::printf("dungeons: %d in 36 squares, %d before\n", count, old);
		CHECK(count >= 8 && whole == 5 && old == 0);
		// Whatever the plan, the key is never behind its own door.
		for (std::uint32_t seed = 0; seed < 400; ++seed)
		{
			Dungeon dungeon;
			dungeon.Seed = seed * 7919u;
			dungeon.Plan(int(seed % 25));
			const auto countOf = [&](Dungeon::Room kind) { return std::count(dungeon.Rooms.begin(), dungeon.Rooms.end(), kind); };
			const auto locks = std::count(dungeon.East.begin(), dungeon.East.end(), Dungeon::Way::Locked) + std::count(dungeon.South.begin(), dungeon.South.end(), Dungeon::Way::Locked);
			if (countOf(Dungeon::Room::Entry) != 1 || countOf(Dungeon::Room::Key) != 1 || countOf(Dungeon::Room::Hoard) != 1 || locks != 1) { CHECK(false); break; }
		}

		// Its spikes, its nests, its door.
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population creatures(MakeBestiary(tiles), 9);
		creatures.Appearing = false;
		Player player;
		player.Bag() = {};
		player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		Delve delve(f.Blocks, f.Items);
		std::string told;
		delve.Tells = [&](const std::string& what) { told = what; };
		const auto run = [&](float seconds)
		{
			for (int i = 0; i < int(seconds * 60.0f); ++i)
			{
				const glm::ivec3 foot = BlockAt(player.GetBody().Position + glm::vec3(0.0f, 0.03f, 0.0f));
				world.BlockAt(foot).OnTouched(world, foot);
				world.Advance(1.0f / 60.0f);
				delve.Update(world, creatures, player, 1.0f / 60.0f);
			}
		};
		world.SetBlock({ 8, 10, 8 }, f.Blocks.Find("pointes"));
		run(0.3f);
		CHECK(player.Health().Vigour() == 100.0f);                 // time to step off
		run(0.5f);
		CHECK(player.Health().Vigour() < 95.0f && player.Health().Vigour() > 80.0f);
		player.GetBody().Position = { 4.5f, 10.0f, 4.5f };
		run(3.0f);
		CHECK(world.GetBlock({ 8, 10, 8 }) == f.Blocks.Find("pointes") && world.GetMeta({ 8, 10, 8 }) == 0);
		for (int y = 10; y < 13; ++y) for (int x = 0; x < 16; ++x) world.SetBlock({ x, y, 7 }, f.Blocks.Find("schiste"));
		world.SetBlock({ 4, 10, 10 }, f.Blocks.Find("nid"));
		run(3.0f);
		CHECK(creatures.Count() == 0);                             // not through a wall
		player.GetBody().Position = { 6.5f, 10.0f, 13.5f };
		run(1.0f);
		CHECK(creatures.Count() == 2);
		run(30.0f);
		CHECK(creatures.Count() == 4);                             // no more than that
		for (int y = 10; y < 13; ++y) for (int x = 3; x < 6; ++x) world.SetBlock({ x, y, 7 }, f.Blocks.Find("porte_scellee"));
		player.Open(Station::Lock, { 4, 11, 7 });
		run(0.05f);
		CHECK(told == "It takes a Dungeon Key" && world.GetBlock({ 4, 11, 7 }) != kAir && player.LastOpened() == Station::Hand);
		player.Bag().Add(*f.Items.Find("cle_donjon"), 1);
		player.Open(Station::Lock, { 4, 11, 7 });
		run(0.05f);
		CHECK(world.GetBlock({ 3, 10, 7 }) == kAir && world.GetBlock({ 5, 12, 7 }) == kAir && world.GetBlock({ 6, 11, 7 }) != kAir && player.Bag().CountOf(*f.Items.Find("cle_donjon")) == 0);
		Random dice(3);
		for (const char* key : { "tresor", "coffre_cle" }) for (const Drop& drop : f.Blocks.Get(f.Blocks.Find(key)).Leaves({ world, glm::ivec3(0) }, dice)) CHECK(f.Items.Find(drop.Item) != nullptr);
		for (const char* key : { "lame_gardien", "oeil_donjon", "cape_ombre" }) CHECK(f.Items.Find(key) != nullptr);
		CHECK(f.Items.Find("lame_ferrane")->Strength() > f.Items.Find("serpe_ferrane")->Strength() && f.Items.Find("lame_ferrane")->Sweeps() > 0.0f);
	}

	void TestOldGeode(const Fixture& f)
	{
		TileSet tiles;
		const float dt = 1.0f / 60.0f;
		// Someone with a wall behind who steps aside, or someone who stands in the open and strikes.
		const auto fight = [&](bool lures, float most, float& left, float& harm)
		{
			World world(f.Blocks);
			Flatland(world, f);
			if (lures) for (int y = 10; y < 15; ++y) for (int i = -14; i <= 30; ++i) for (const glm::ivec3& at : { glm::ivec3(i, y, -14), glm::ivec3(i, y, 30), glm::ivec3(-14, y, i), glm::ivec3(30, y, i) }) world.SetBlock(at, f.Blocks.Find("schiste"));
			Population creatures(MakeBestiary(tiles), 21);
			creatures.Appearing = false;
			Volley volley(tiles);
			creatures.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { volley.Throw(from, velocity, shot, true); };
			Drop fell;
			creatures.OnFell = [&](const Drop& drop) { if (drop.Item == "noyau_geode") fell = drop; };
			Vitals prey;
			harm = 0.0f;
			glm::vec3 me(8.5f, 10.0f, 27.0f);
			Creature& boss = creatures.Add(*creatures.Find("vieille_geode"), { 8.5f, 10.5f, 14.5f });
			float time = 0.0f;
			for (int i = 0; time < most && fell.Item.empty(); ++i, time += dt)
			{
				const float before = prey.Vigour();
				creatures.Update(world, me, &prey, 1.0f, dt);
				harm += before - prey.Vigour();
				prey = Vitals();
				volley.Update(world, creatures, dt);
				if (!creatures.Great()) break;
				const glm::vec3 way = boss.GetBody().Velocity, gap = me - boss.GetBody().Position;
				if (lures && glm::length(glm::vec2(way.x, way.z)) > 3.0f && glm::length(gap) < 12.0f)
				{
					const glm::vec3 aside = glm::normalize(glm::vec3(-way.z, 0.0f, way.x));
					me += aside * ((glm::dot(aside, gap) >= 0.0f ? 1.0f : -1.0f) * 4.3f * dt);
					me = glm::clamp(me, glm::vec3(-12.5f, 10.0f, -12.5f), glm::vec3(28.5f, 10.0f, 28.5f));
				}
				if (i % 24 == 0) creatures.Strike(boss, 12.0f, me);
			}
			left = creatures.Great() ? boss.Greatness() : 0.0f;
			if (lures) CHECK(fell.Item == "noyau_geode" && fell.Count >= 5);
			return time;
		};
		float left = 1.0f, harm = 0.0f;
		const float time = fight(true, 240.0f, left, harm);
		std::printf("the Old Geode: beaten in %.0f s, %.0f taken\n", time, harm);
		CHECK(left == 0.0f && time > 20.0f && time < 200.0f);
		fight(false, 40.0f, left, harm);
		std::printf("in the open for 40 s: %.2f left, %.0f taken\n", left, harm);
		CHECK(left > 0.3f && harm > 60.0f);
		std::vector<BodyPart> parts;
		Population(MakeBestiary(tiles), 1).Find("vieille_geode")->Make()->Build(parts);
		CHECK(parts.size() >= 18 && parts.size() <= 40);

		// The hammer: nine at a time, rock only, and never a chest.
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		player.Pitch = -1.55f;
		player.Bag() = {};
		player.Bag().Add(*f.Items.Find("marteau_geode"), 1);
		world.SetBlock({ 7, 9, 8 }, f.Blocks.Find("rangement"));
		world.SetBlock({ 9, 9, 8 }, f.Blocks.Find("terreau"));
		PlayerIntent mine;
		mine.Break = true;
		int frames = 0;
		while (world.GetBlock({ 8, 9, 8 }) != kAir && ++frames < 300) player.Update(world, mine, dt);
		mine.Break = false;
		int most = 0, gone = 0;
		const auto count = [&] { int holes = 0; for (int z = 7; z <= 9; ++z) for (int x = 7; x <= 9; ++x) holes += world.GetBlock({ x, 9, z }) == kAir; return holes; };
		for (int i = 0, last = count(); i < 12; ++i) { player.Update(world, mine, dt); gone = count(); most = std::max(most, gone - last); last = gone; }
		CHECK(frames < 60 && gone == 7 && most == 1);
		CHECK(world.GetBlock({ 7, 9, 8 }) == f.Blocks.Find("rangement") && world.GetBlock({ 9, 9, 8 }) == f.Blocks.Find("terreau") && world.GetBlock({ 8, 8, 8 }) != kAir);
	}

	void TestSea(const Fixture& f)
	{
		// What grows there, and that older worlds keep theirs as it was near the start.
		const TerraceGenerator now(f.Blocks, 42), before(f.Blocks, 42, 3);
		const char* const keys[] = { "algue", "herbe_mer", "algue_lueur", "coquille", "corail_rose", "corail_or", "corail_bleu", "eau", "cache" };
		std::map<std::string, int> count, old;
		int loose = 0;
		for (int z = -14; z < 14; ++z)
			for (int x = -14; x < 14; ++x)
				if (now.GroundHeight(x * kSectionSize + 8, z * kSectionSize + 8) < kSeaLevel - 3)
				{
					const ColumnData column = now.Generate({ x, z }), was = before.Generate({ x, z });
					const auto block = [&](const ColumnData& in, int s, int cell) { return in.Blocks[std::size_t(s)]->Ids[std::size_t(cell)]; };
					for (int s = 0; s <= kSeaLevel / kSectionSize; ++s)
						for (int cell = 0; cell < kSectionVolume; ++cell)
							for (const char* key : keys)
							{
								const BlockId id = f.Blocks.Find(key);
								old[key] += block(was, s, cell) == id;
								if (block(column, s, cell) != id) continue;
								++count[key];
								if (f.Blocks.Traits(id).Wet)   // on something, and never out of the water
								{
									const int under = cell >= kSectionSize * kSectionSize ? block(column, s, cell - kSectionSize * kSectionSize) : s > 0 ? block(column, s - 1, cell + kSectionVolume - kSectionSize * kSectionSize) : 0;
									if (under != id && !f.Blocks.Traits(BlockId(under)).Solid)
									{
										++loose;
										std::printf("loose: %s at %d %d %d, over %s\n", key, x * kSectionSize + (cell & kSectionMask), s * kSectionSize + (cell >> (2 * kSectionBits)), z * kSectionSize + ((cell >> kSectionBits) & kSectionMask), f.Blocks.Get(BlockId(under)).Key().c_str());
									}
									loose += s * kSectionSize + (cell >> (2 * kSectionBits)) >= kSeaLevel;
								}
							}
				}
		for (const char* key : keys) std::printf("%s %d  ", key, count[key]);
		std::printf("\n");
		for (const char* key : keys) CHECK(count[key] > 0);
		CHECK(loose == 0 && old["algue"] == 0 && old["corail_rose"] == 0 && old["coquille"] == 0);

		// They come by themselves around who dives.
		{
			World sea(f.Blocks);
			const TerraceGenerator land(f.Blocks, 11);
			glm::ivec3 deep(0, kSeaLevel, 0);
			for (int z = -400; z < 400; z += 8) for (int x = -400; x < 400; x += 8) if (const int ground = land.GroundHeight(x, z); ground < deep.y) deep = { x, ground, z };
			std::printf("seed 11, deep sea at %d %d %d\n", deep.x, deep.y, deep.z);
			const ColumnPos middle = ColumnPos::Of(deep.x, deep.z);
			for (int z = middle.Z - 4; z <= middle.Z + 4; ++z) for (int x = middle.X - 4; x <= middle.X + 4; ++x) { Column& column = sea.Add({ x, z }); column.Data = land.Generate({ x, z }); column.Generated = true; }
			TileSet tiles;
			Population population(MakeBestiary(tiles), 9);
			for (int i = 0; i < 20 * 60; ++i) population.Update(sea, { float(deep.x) + 0.5f, float(deep.y) + 2.0f, float(deep.z) + 0.5f }, nullptr, 0.0f, 1.0f / 60.0f);
			int swimmers = 0;
			for (const CreatureKind& kind : population.Kinds()) if (kind.Swims) { swimmers += population.CountOf(kind); std::printf("%s %d  ", kind.Name.c_str(), population.CountOf(kind)); }
			std::printf("after 20 s in the sea\n");
			CHECK(swimmers >= 4);
		}

		// A basin.
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId water = f.Blocks.Find("eau"), wall = f.Blocks.Find("schiste"), kelp = f.Blocks.Find("algue");
		for (int y = 10; y <= 18; ++y) for (int z = 3; z <= 29; ++z) for (int x = 3; x <= 29; ++x) world.SetBlock({ x, y, z }, x == 3 || z == 3 || x == 29 || z == 29 ? wall : water);
		const Block& weed = f.Blocks.Get(kelp);
		CHECK(weed.CanBePut(world, { 8, 10, 8 }, 0) && !weed.CanBePut(world, { 8, 12, 8 }, 0) && !weed.CanBePut(world, { 1, 10, 1 }, 0));
		for (int y = 10; y < 14; ++y) world.SetBlock({ 8, y, 8 }, kelp);
		int broken = 0;
		world.OnBroken = [&](const BrokenBlock&, const Block& block) { broken += block.Id() == kelp; };
		world.Break({ 8, 11, 8 });
		for (int i = 0; i < 60; ++i) world.Advance(1.0f / 60.0f);
		CHECK(world.GetBlock({ 8, 10, 8 }) == kelp && broken == 3);
		for (int y = 11; y < 14; ++y) CHECK(world.GetBlock({ 8, y, 8 }) == water && world.GetMeta({ 8, y, 8 }) == 0);
		// Those of the sea stay in it.
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		Random dice(5);
		for (const char* key : { "rubanelle", "cloche_mer", "machoire", "grande_voile", "etincelle", "dos_mousse", "marche_cote", "longue_anguille" })
		{
			population.Clear();
			Creature& who = population.Add(*population.Find(key), { 16.5f, 14.0f, 16.5f });
			CHECK(population.Find(key)->Swims && f.Items.Find(who.Leaves(dice).Item));
			float went = 0.0f;
			for (int i = 0; i < 1800; ++i)
			{
				population.Update(world, { 60.5f, 14.0f, 16.5f }, nullptr, 0.0f, 1.0f / 60.0f);
				went = std::max(went, glm::length(who.GetBody().Position - glm::vec3(16.5f, 14.0f, 16.5f)));
				if (!who.GetBody().InFluid()) { std::printf("%s out of the water at %.1f %.1f %.1f\n", key, who.GetBody().Position.x, who.GetBody().Position.y, who.GetBody().Position.z); CHECK(false); break; }
			}
			CHECK(went > 1.5f);
		}
		// The Snagjaw bites who swims there, and leaves alone who stands on the bank.
		population.Clear();
		population.Add(*population.Find("machoire"), { 16.5f, 10.2f, 20.5f });
		Vitals dry, wet;
		for (int i = 0; i < 600; ++i) population.Update(world, { 16.5f, 19.1f, 16.5f }, &dry, 0.0f, 1.0f / 60.0f);
		CHECK(dry.Vigour() == 100.0f);
		for (int i = 0; i < 900; ++i) population.Update(world, { 16.5f, 12.0f, 16.5f }, &wet, 0.0f, 1.0f / 60.0f);
		CHECK(wet.Vigour() < 95.0f && wet.Vigour() > 20.0f);
		// Flippers.
		float swam[2];
		for (const bool helped : { false, true })
		{
			Player player;
			player.GetBody().Position = { 16.5f, 13.0f, 26.5f };
			if (helped) player.Helped.Swims = 0.8f;
			PlayerIntent swim;
			swim.Walk = { 0.0f, 1.0f };
			for (int i = 0; i < 120; ++i) player.Update(world, swim, 1.0f / 60.0f);
			swam[helped] = 26.5f - player.GetBody().Position.z;
		}
		CHECK(swam[1] > swam[0] * 1.5f);
	}

	void TestFeel(const Fixture& f)
	{
		const float dt = 1.0f / 60.0f;
		World world(f.Blocks);
		Flatland(world, f);
		// Pushed away from the blow, further by a harder one, and one stands again soon after.
		float went[2];
		for (const bool hard : { false, true })
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
			for (int i = 0; i < 10; ++i) player.Update(world, {}, dt);
			player.Health().Blow({ 13.5f, 10.0f, 16.5f }, hard ? 20.0f : 4.0f);
			const Vitals::Push push = player.Health().TakePush();
			CHECK(push.Harm > 0.0f && player.Health().TakePush().Harm == 0.0f);
			player.Shove(push.From, push.Harm);
			CHECK(player.BlowSide().x < -0.9f && player.Lean().x > 0.0f);   // from the left
			for (int i = 0; i < 60; ++i) player.Update(world, {}, dt);
			went[hard] = player.GetBody().Position.x - 16.5f;
			CHECK(std::abs(player.GetBody().Position.z - 16.5f) < 0.05f && glm::length(player.GetBody().Velocity) < 1.0f && glm::length(player.Lean()) < 0.001f);
		}
		std::printf("pushed by %.2f and %.2f blocks\n", went[0], went[1]);
		CHECK(went[0] > 0.3f && went[1] > went[0] + 0.4f && went[1] < 4.0f);
		{
			Player player;   // not into a wall, nor while it flies
			player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
			world.SetBlock({ 17, 10, 16 }, f.Blocks.Find("schiste"));
			world.SetBlock({ 17, 11, 16 }, f.Blocks.Find("schiste"));
			player.Shove({ 13.5f, 10.0f, 16.5f }, 20.0f);
			for (int i = 0; i < 30; ++i) player.Update(world, {}, dt);
			CHECK(player.GetBody().Position.x < 16.75f);
			player.Flying = true;
			player.GetBody().Velocity = glm::vec3(0.0f);
			player.Shove({ 13.5f, 10.0f, 16.5f }, 20.0f);
			CHECK(player.GetBody().Velocity == glm::vec3(0.0f));
		}
		// Everything that can be held has a shape in the hand, in few enough boxes.
		TileSet tiles;
		HandView view(tiles);
		HandMotion motion;
		ItemModels models(tiles);
		Figure figure(tiles);
		std::size_t most = 0;
		for (std::size_t id = 0; id < f.Items.Count(); ++id)
		{
			const auto cut = ItemModel::Of(f.Items.Get(ItemId(id)), f.Tiles, 0).Pieces;
			for (const ItemModel::Piece& piece : cut) CHECK(glm::all(glm::greaterThan(piece.High, piece.Low)));
			most = std::max(most, cut.size());
			if (cut.empty()) { std::printf("no shape: %s\n", f.Items.Get(ItemId(id)).Key().c_str()); CHECK(false); }
		}
		std::printf("in the hand: at most %d boxes\n", int(most));
		CHECK(most <= ItemModel::kMostPieces);
		// Blocks have in the hand the shape they have in the world.
		const auto model = [&](const char* key) { return ItemModel::Of(*f.Items.Find(key), f.Tiles, 0); };
		CHECK(model("schiste").Is == ItemModel::Kind::Block && model("schiste").Pieces.size() == 1);
		CHECK(model("escalier_schiste").Is == ItemModel::Kind::Block && model("escalier_schiste").Pieces.size() == 2);
		CHECK(model("arc_bois").Is == ItemModel::Kind::Bow && model("burin_ferrane").Is == ItemModel::Kind::Tool && model("frisette").Is == ItemModel::Kind::Flat);
		// It stays nearer than any wall, held still or swung.
		Player player;
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		player.Bag().Add(*f.Items.Find("burin_ferrane"), 1);
		float far = 0.0f;
		for (int i = 0; i < 120; ++i)
		{
			motion.Update(player, i > 60, i == 100, dt);
			figure.Update(player, dt);
			std::vector<BodyPart> parts;
			view.Build(world, player, motion, models, parts);
			CHECK(parts.size() >= 3);
			for (const BodyPart& part : parts) far = std::max(far, glm::dot(part.Center - player.Eye(), player.Forward()));
		}
		// Seen from outside, all of the player is where its body is.
		std::vector<BodyPart> seen;
		figure.Build(world, player, motion, models, 1.0f, seen);
		CHECK(seen.size() > 15);
		float top = 0.0f;
		for (const BodyPart& part : seen)
		{
			const glm::vec3 from = part.Center - player.GetBody().Position;
			top = std::max(top, from.y);
			CHECK(from.y > -0.1f && glm::length(glm::vec2(from.x, from.z)) < 1.6f);
		}
		CHECK(top > 1.6f && top < 2.4f);
		std::printf("the hand reaches %.2f ahead\n", far);
		CHECK(far > 0.2f && far < 0.5f);
		// Bits fly, and are gone soon.
		{
			TileSet painted;
			const std::uint16_t plain = painted.Index("lueur"), stone = painted.Index("schiste"), tuft = painted.Index("frisette");
			CHECK(Debris::Of(painted, stone, plain, 0.05f).Tile == stone);
			const Debris::Look bits = Debris::Of(painted, tuft, plain, 0.05f);
			CHECK(bits.Tile == plain);
			CHECK(bits.Color.g > 0.2f);
			CHECK(bits.Color.g < 0.95f);
		}
		Debris debris;
		debris.Burst(world, { 16.5f, 12.0f, 16.5f }, { 0, 1, 0 }, 2.0f, 500, {});
		CHECK(debris.Count() == Debris::kMost);
		for (int i = 0; i < 60; ++i) debris.Update(world, dt);
		CHECK(debris.Count() == 0);
		// The wing has its own place: put on by use, the other one comes back to the bag.
		{
			Player wearer;
			wearer.GetBody().Position = { 10.5f, 10.0f, 10.5f };
			wearer.Bag().Add(*f.Items.Find("aile_feuille"), 1);
			wearer.Bag().Add(*f.Items.Find("aile_pli"), 1);
			PlayerIntent use;
			use.Use = true;
			wearer.Bag().Select(0);
			wearer.Update(world, use, dt);
			CHECK(wearer.Sails() == f.Items.Find("aile_feuille") && wearer.Trinkets[0].Empty());
			wearer.Update(world, {}, dt);
			wearer.Bag().Select(1);
			wearer.Update(world, use, dt);
			CHECK(wearer.Sails() == f.Items.Find("aile_pli") && wearer.Bag().CountOf(*f.Items.Find("aile_feuille")) == 1 && wearer.Bag().CountOf(*f.Items.Find("aile_pli")) == 0);
		}
	}

	// More rows with a backpack, nothing lost when it goes, and older saves as they were.
	// Every thing that is worn has one place or the three of the trinkets, goes there from the bag, and comes back.
	void TestWardrobe(const Fixture& f)
	{
		using Wardrobe::Outcome;
		int worn = 0;
		for (std::size_t id = 0; id < f.Items.Count(); ++id)
		{
			const Item& item = f.Items.Get(ItemId(id));
			int places = 0;
			for (int i = 0; i < Wardrobe::kPlaces; ++i) places += Wardrobe::Fits(Wardrobe::Place(i), item);
			CHECK(places == 0 || places == 1 || places == 3);
			Player player;
			player.Bag().Add(item, 1);
			CHECK((Wardrobe::PutOn(player, 0) == Outcome::Done) == (places > 0));
			CHECK(player.Bag().CountOf(item) == (places > 0 ? 0 : 1));
			if (!places) continue;
			++worn;
			for (int i = 0; i < Wardrobe::kPlaces; ++i)
			{
				if (Wardrobe::At(player, Wardrobe::Place(i)).Empty()) continue;
				CHECK(Wardrobe::At(player, Wardrobe::Place(i)).What == &item && !Wardrobe::Told(player, Wardrobe::Place(i)).empty());
				CHECK(Wardrobe::TakeOff(player, Wardrobe::Place(i)) == Outcome::Done && Wardrobe::At(player, Wardrobe::Place(i)).Empty());
			}
			CHECK(player.Bag().CountOf(item) == 1 && player.Bag().Slots() == Inventory::kSlots);
		}
		CHECK(worn > 20);
		// The old one goes back to the bag, even a full one; nothing is lost when there is no room.
		Player player;
		const Item &leaf = *f.Items.Find("manteau_feuillet"), &iron = *f.Items.Find("manteau_ferrane"), &stone = *f.Items.Find("planches");
		player.Bag().Add(leaf, 1);
		CHECK(Wardrobe::PutOn(player, Wardrobe::Place::Head, 0) == Outcome::Nothing && Wardrobe::PutOn(player, Wardrobe::Place::Shoulders, 0) == Outcome::Done);
		player.Bag().Add(iron, 1);
		player.Bag().Add(stone, stone.MaxStack() * (Inventory::kSlots - 1));
		CHECK(Wardrobe::PutOn(player, 0) == Outcome::Done && player.Worn.What == &iron && player.Bag().At(0).What == &leaf);
		player.Bag().Take(leaf, 1);
		player.Bag().Add(stone, stone.MaxStack());
		CHECK(Wardrobe::TakeOff(player, Wardrobe::Place::Shoulders) == Outcome::Full && player.Worn.What == &iron);
		// Trinkets: an empty place first, never the same twice.
		Player other;
		std::vector<const Item*> charms;
		for (std::size_t id = 0; id < f.Items.Count(); ++id) if (Wardrobe::Fits(Wardrobe::Place::CharmA, f.Items.Get(ItemId(id)))) charms.push_back(&f.Items.Get(ItemId(id)));
		for (int i = 0; i < 4; ++i) other.Bag().Add(*charms[std::size_t(i)], 1);
		for (int i = 0; i < 3; ++i) CHECK(Wardrobe::PutOn(other, i) == Outcome::Done && other.Trinkets[std::size_t(i)].What == charms[std::size_t(i)]);
		CHECK(Wardrobe::PutOn(other, Wardrobe::Place::CharmB, 3) == Outcome::Done && other.Trinkets[1].What == charms[3] && other.Bag().CountOf(*charms[1]) == 1);
		other.Bag().Add(*charms[0], 1);
		int slot = 0;
		while (other.Bag().At(slot).What != charms[0]) ++slot;
		CHECK(Wardrobe::PutOn(other, Wardrobe::Place::CharmC, slot) == Outcome::Twice && other.Bag().CountOf(*charms[0]) == 1);
	}

	void TestBackpacks(const Fixture& f)
	{
		const Item &small = *f.Items.Find("sac_dos"), &large = *f.Items.Find("grand_sac"), &stone = *f.Items.Find("schiste");
		const float dt = 1.0f / 60.0f;
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.GetBody().Position = { 10.5f, 10.0f, 10.5f };
		Inventory& bag = player.Bag();
		PlayerIntent use;
		use.Use = true;
		const auto wear = [&](const Item& pack)
		{
			bag.Add(pack, 1);
			for (int i = 0; i < bag.Slots(); ++i) if (bag.At(i).What == &pack) { bag.Swap(i, 0); break; }
			bag.Select(0);
			for (int i = 0; i < 30; ++i) player.Update(world, {}, dt);
			player.Update(world, use, dt);
			player.Update(world, {}, dt);
		};
		CHECK(bag.Slots() == Inventory::kSlots && bag.Add(stone, stone.MaxStack() * Inventory::kMost) == stone.MaxStack() * (Inventory::kMost - Inventory::kSlots));
		bag = {};
		wear(small);
		CHECK(player.Packs() == &small && bag.Slots() == 40 && bag.CountOf(small) == 0);
		wear(large);
		CHECK(player.Packs() == &large && bag.Slots() == 48 && bag.CountOf(small) == 1 && bag.CountOf(large) == 0);
		// Full to the last row: it cannot go.
		bag.Take(small, 1);
		bag.Add(stone, stone.MaxStack() * 48);
		CHECK(bag.CountOf(stone) == stone.MaxStack() * 48);
		CHECK(!Backpack::Change(player.Pack, nullptr, bag) && !Backpack::Change(player.Pack, dynamic_cast<const Backpack*>(&small), bag) && player.Packs() == &large && bag.CountOf(stone) == stone.MaxStack() * 48);
		// Written down and read again.
		Inventory again;
		again.Load(bag.Save(), f.Items);
		CHECK(again.Slots() == 48 && again.CountOf(stone) == stone.MaxStack() * 48);
		Inventory old;
		old.Load("schiste:3;-:0;planches:5;", f.Items);
		CHECK(old.Slots() == Inventory::kSlots && old.At(0).Count == 3 && old.At(2).Count == 5);
		// With room it goes, back to the bag.
		bag.Take(stone, stone.MaxStack() * 17);
		CHECK(Backpack::Change(player.Pack, nullptr, bag) && !player.Packs() && bag.Slots() == Inventory::kSlots && bag.CountOf(large) == 1);
		bag.Add(stone, stone.MaxStack() * 5);
		CHECK(bag.CountOf(stone) == stone.MaxStack() * 31);
	}

	void TestWays(const Fixture& f)
	{
		const float dt = 1.0f / 60.0f;
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId rock = f.Blocks.Find("schiste");
		// A wall ten high: the hook takes one to its top, no other way.
		for (int y = 10; y < 20; ++y) for (int x = 12; x < 21; ++x) world.SetBlock({ x, y, 8 }, rock);
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 15.5f };
			player.Pitch = 0.85f;
			player.Bag().Add(*f.Items.Find("grappin"), 1);
			for (int i = 0; i < 20; ++i) player.Update(world, {}, dt);
			PlayerIntent hold;
			hold.Use = true;
			player.Update(world, hold, dt);
			CHECK(player.Hook().On && player.Bag().Held().Wear == 1);
			for (int i = 0; i < 90; ++i) player.Update(world, hold, dt);
			CHECK(player.Hook().On && player.GetBody().Position.y > 14.0f && glm::length(player.GetBody().Velocity) < 1.0f);   // it hangs there
			CHECK(player.Bag().Held().Wear == 1);
			PlayerIntent leap = hold;
			leap.Jump = true;
			const float hung = player.GetBody().Position.y;
			player.Update(world, leap, dt);
			CHECK(!player.Hook().On && player.GetBody().Velocity.y > 6.0f);
			for (int i = 0; i < 12; ++i) player.Update(world, leap, dt);
			CHECK(!player.Hook().On && player.GetBody().Position.y > hung + 0.8f);   // it does not bite again by itself
			// Let go, one falls; the block taken away, too.
			for (int i = 0; i < 120; ++i) player.Update(world, {}, dt);
			CHECK(player.GetBody().Position.y < 10.1f);
			player.Update(world, hold, dt);
			CHECK(player.Hook().On);
			world.SetBlock(player.Hook().Block, kAir);
			player.Update(world, hold, dt);
			CHECK(!player.Hook().On);
			// Nothing to bite in the sky.
			player.Update(world, {}, dt);
			player.Pitch = 1.5f;
			player.Yaw = 3.14f;
			player.Update(world, hold, dt);
			CHECK(!player.Hook().On && !player.TakeTold().empty());
		}
		// The wing: far for a little height, never higher than where it left, and a thrust of speed downwards.
		const auto fly = [&](auto pitch, float seconds, float& farthest, float& highest)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 90.0f, 16.5f };
			player.Sail = { f.Items.Find("aile_pli"), 1, 0 };
			PlayerIntent hold;
			hold.Jump = true;
			highest = 0.0f;
			float fastest = 0.0f;
			for (int i = 0; i < int(seconds * 60.0f); ++i)
			{
				player.Pitch = pitch(float(i) * dt);
				player.Update(world, hold, dt);
				if (i > 60) highest = std::max(highest, player.GetBody().Position.y);
				fastest = std::max(fastest, glm::length(player.GetBody().Velocity));
				farthest = glm::length(glm::vec2(player.GetBody().Position.x - 16.5f, player.GetBody().Position.z - 16.5f));
			}
			CHECK(player.Soaring());
			return fastest;
		};
		float far = 0.0f, high = 0.0f;
		const float level = fly([](float) { return 0.0f; }, 8.0f, far, high);
		std::printf("level: %.0f blocks in 8 s, at most %.1f a second\n", far, level);
		CHECK(far > 45.0f && high < 90.0f);
		const float dive = fly([](float t) { return t < 2.0f ? -0.9f : 0.35f; }, 6.0f, far, high);
		std::printf("dive: %.0f blocks in 6 s, at most %.1f a second, highest %.1f\n", far, dive, high);
		CHECK(dive > level + 6.0f && high < 90.0f);
		for (const float turn : { 1.0f, 2.0f, 4.0f }) { fly([&](float t) { return 0.7f * std::sin(t * turn); }, 5.0f, far, high); CHECK(high < 90.0f); }
		// Over a vent one goes up and stays there; over hot rock, only with a wing.
		for (const char* key : { "souffleur", "brasier" })
			for (const bool wing : { false, true })
			{
				world.SetBlock({ 26, 9, 26 }, f.Blocks.Find(key));
				Player player;
				player.GetBody().Position = { 26.5f, 10.0f, 26.5f };
				if (wing) player.Sail = { f.Items.Find("aile_pli"), 1, 0 };
				PlayerIntent hold;
				hold.Jump = wing;
				player.Pitch = 1.5f;
				float top = 0.0f;
				for (int i = 0; i < 60 * 8; ++i) { player.Update(world, hold, dt); player.GetBody().Position.x = player.GetBody().Position.z = 26.5f; top = std::max(top, player.GetBody().Position.y - 10.0f); }
				std::printf("%s%s: up to %.1f\n", key, wing ? " with a wing" : "", top);
				if (std::string(key) == "souffleur") CHECK(top > 8.0f && top < 24.0f);
				else CHECK(wing ? top > 3.0f && top < 26.0f : top < 0.5f);
			}
		// A pad throws back up, higher with the jump, and nobody is hurt.
		world.SetBlock({ 26, 9, 26 }, f.Blocks.Find("tremplin"));
		float tops[2];
		for (const bool jump : { false, true })
		{
			Player player;
			player.GetBody().Position = { 26.5f, 22.0f, 26.5f };
			PlayerIntent hold;
			hold.Jump = jump;
			bool down = false;
			tops[jump] = 0.0f;
			for (int i = 0; i < 60 * 3; ++i)
			{
				player.Update(world, hold, dt);
				down |= player.GetBody().Position.y < 10.3f;
				if (down) tops[jump] = std::max(tops[jump], player.GetBody().Position.y - 10.0f);
			}
			CHECK(player.Health().Vigour() == 100.0f);
		}
		std::printf("bounce: %.1f, with the jump %.1f\n", tops[0], tops[1]);
		CHECK(tops[0] > 3.0f && tops[1] > 6.0f && tops[1] < 7.5f);
	}

	void TestOmens()
	{
		const Omens omens(42);
		int restless = 0, stars = 0;
		for (int day = 1; day <= 200; ++day)
		{
			restless += omens.Of(day) == Omen::Restless;
			stars += omens.Of(day) == Omen::Starfall;
			CHECK(omens.Now(day, 0.5f) == Omen::None && omens.Now(day, 0.9f) == omens.Now(day + 1, 0.1f));   // the same one after midnight
		}
		CHECK(restless >= 38 && restless <= 41 && stars >= 38 && stars <= 41);

		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_nuits";
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 4000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
		const auto begin = [&](int omen) { std::filesystem::remove_all(folder); GameOptions options; options.ViewDistance = 2; options.Seed = 1234; options.Omen = omen; return options; };
		{
			// Held out, it gives something; slept through, nothing.
			for (const bool slept : { false, true })
			{
				GameSession session(renderer, begin(1), folder.string());
				wait(session);
				const Item& dust = *session.Items().Find("poussiere_etoile");
				const int before = session.GetPlayer().Bag().CountOf(dust);
				session.Creatures().Appearing = false;
				session.Day().Time = 0.85f;
				session.Update({}, 1.0f / 60.0f);
				CHECK(session.Tonight() == Omen::Restless && session.Beaten() == 0);
				const glm::vec3 at = session.GetPlayer().GetBody().Position;
				for (int i = 0; i < 6; ++i) session.Creatures().Strike(session.Creatures().Add(*session.Creatures().Find(i % 2 ? "crachesilex" : "grisou"), at + glm::vec3(3.0f, 1.0f, 0.0f)), 900.0f, at);
				CHECK(session.Beaten() == 6);
				if (slept) session.GetPlayer().Open(Station::Rest, BlockAt(at));
				else session.Day().Time = 0.215f;
				for (int i = 0; i < 600; ++i) session.Update({}, 1.0f / 60.0f);
				CHECK(session.Tonight() == Omen::None && session.GetPlayer().Bag().CountOf(dust) == before + (slept ? 0 : 2));
			}
		}
		{
			// A star lands near, and can be dug up.
			GameSession session(renderer, begin(2), folder.string());
			wait(session);
			session.Creatures().Appearing = false;
			session.Day().Time = 0.80f;
			const BlockId star = session.Blocks().Find("etoile");
			int fallen = 0;
			session.GetWorld().OnPut = [&](const glm::ivec3&, const Block& block) { fallen += block.Id() == star; };
			for (int i = 0; i < 60 * 150; ++i) session.Update({}, 1.0f / 60.0f);
			std::printf("stars fallen in 150 s: %d\n", fallen);
			CHECK(fallen >= 1 && fallen <= 8);
		}
		std::filesystem::remove_all(folder);
	}

	void TestTalents()
	{
		const auto& all = Talents::All();
		std::set<std::string> keys;
		for (std::size_t i = 0; i < all.size(); ++i)
		{
			const Talent& rival = all[Talents::Rival(i)];
			CHECK(keys.insert(all[i].Key).second && rival.Of == all[i].Of && rival.Rank == all[i].Rank && all[i].Rank <= Callings::kHighest);
		}
		Callings learnt;
		Talents gifts;
		CHECK(gifts.Waiting(learnt) == 0 && !gifts.Take(0, learnt));
		learnt.Learn(Calling::Delver, 150.0f);                        // rank 3
		CHECK(gifts.Waiting(learnt) == 1 && gifts.Take(0, learnt) && !gifts.Take(0, learnt) && gifts.Waiting(learnt) == 0);
		CHECK(gifts.Sum().Dig > 0.2f && gifts.Swaps(1));
		CHECK(gifts.Take(1, learnt) && !gifts.Has(0) && gifts.Sum().Dig == 0.0f && gifts.Sum().Finds > 0.0f);
		CHECK(!gifts.Take(2, learnt));
		learnt.Learn(Calling::Keeper, 1e6f);
		CHECK(gifts.Waiting(learnt) == 3);
		Talents copy;
		copy.Load(gifts.Save() + "nobody");
		CHECK(copy.Has(1) && copy.Save() == gifts.Save());
	}

	void TestAtlas()
	{
		Atlas atlas;
		int asked = 0;
		atlas.ColorAt = [&](int x, int) { ++asked; return glm::vec3(x < 0 ? 0.2f : 0.8f); };
		atlas.Update({ 0.0f, 50.0f, 0.0f });
		CHECK(asked == Atlas::kPerUpdate && atlas.Count() > 60);
		for (int i = 0; i < 60; ++i) atlas.Update({ 0.0f, 50.0f, 0.0f });
		CHECK(asked == int(atlas.Count()));                            // once each
		CHECK(atlas.Find(-1, 0) && atlas.Find(-1, 0)->x == 0.2f && atlas.Find(0, 0)->x == 0.8f && !atlas.Find(20, 0));
		Atlas copy;
		copy.ColorAt = atlas.ColorAt;
		copy.Load(atlas.Save());
		CHECK(copy.Count() == atlas.Count() && copy.Save() == atlas.Save() && !copy.Find(0, 0));
		copy.Update({ 0.0f, 50.0f, 0.0f });
		CHECK(copy.Find(0, 0));                                        // where one is, first of all
		for (int i = 0; i < 60; ++i) copy.Update({ 0.0f, 50.0f, 0.0f });
		CHECK(copy.Find(0, 0));
	}

	// The falls, the plants and the lookouts of the ranges, and those who live there.
	void TestHeights(const Fixture& f)
	{
		const TerraceGenerator land(f.Blocks, 7), before(f.Blocks, 7, 7);
		const BlockId water = f.Blocks.Find("eau");
		int falls = 0, rivers = 0, moved = 0, open = 0, tried = 0, shown = 0;
		for (int sz = -16; sz < 16; ++sz) for (int sx = -16; sx < 16; ++sx)
		{
			CHECK(!before.FallIn(sx, sz));
			const auto fall = land.FallIn(sx, sz);
			if (!fall) continue;
			++falls;
			rivers += fall->River;
			CHECK(fall->Lip.y - fall->Foot >= Falls::kLeast - 1);
			if (tried >= 8 || (falls & 1)) continue;
			++tried;
			World world(f.Blocks);
			const ColumnPos middle = ColumnPos::Of(fall->Lip.x, fall->Lip.z);
			for (int z = middle.Z - 2; z <= middle.Z + 2; ++z) for (int x = middle.X - 2; x <= middle.X + 2; ++x) { Column& column = world.Add({ x, z }); column.Data = land.Generate({ x, z }); column.Generated = true; }
			const glm::ivec3 foot(fall->Lip.x + fall->Way.x * 3, fall->Foot + 1, fall->Lip.z + fall->Way.y * 3);
			for (int y = foot.y; y < fall->Lip.y; ++y) open += world.GetBlock({ foot.x, y, foot.z }) != water;
			// Woken all at once, the water stays as it was laid.
			std::vector<std::pair<glm::ivec3, int>> laid;
			const auto each = [&](const auto& visit) { for (int z = -12; z <= 12; ++z) for (int x = -12; x <= 12; ++x) for (int y = std::max(fall->Foot - 6, kSeaLevel + 1); y < fall->Lip.y + 4; ++y) visit(glm::ivec3(fall->Lip.x + x, y, fall->Lip.z + z)); };
			each([&](const glm::ivec3& at) { if (world.GetBlock(at) == water) { laid.push_back({ at, world.GetMeta(at) }); world.Wake(at, 0.1f); } });
			for (int i = 0; i < 200; ++i) world.Advance(0.05f);
			std::size_t after = 0;
			each([&](const glm::ivec3& at) { after += world.GetBlock(at) == water; });
			int changed = std::abs(int(after) - int(laid.size()));
			if (after != laid.size()) each([&](const glm::ivec3& at) { if (world.GetBlock(at) == water && std::none_of(laid.begin(), laid.end(), [&](const auto& one) { return one.first == at; }) && changed < 10000 && ++shown < 6) std::printf("  new water at %d %d %d\n", at.x - fall->Lip.x, at.y - fall->Foot, at.z - fall->Lip.z); });
			for (const auto& [at, meta] : laid) changed += world.GetBlock(at) != water || world.GetMeta(at) != meta;
			if (changed) std::printf("the fall at %d %d %d (%d high) moves: %d cells of %d\n", fall->Lip.x, fall->Lip.y, fall->Lip.z, fall->Lip.y - fall->Foot, changed, int(laid.size()));
			moved += changed;
		}
		std::printf("%d falls in 32 x 32 squares, %d into rivers\n", falls, rivers);
		CHECK(falls > 30 && rivers > 3 && tried == 8 && open == 0 && moved == 0);

		int lookouts = 0, flowers = 0, grass = 0, low = 0;
		for (int sz = -4; sz < 4; ++sz) for (int sx = -4; sx < 4; ++sx)
		{
			const auto site = land.SiteIn(sx, sz);
			if (!site || std::string(site->What->Name()) != "Lookout") continue;
			CHECK(site->Foot.y >= 146 && site->Foot.y == land.GroundHeight(site->Foot.x, site->Foot.z));
			if (++lookouts > 3) continue;
			std::map<std::string, int> blocks;
			const ColumnPos middle = ColumnPos::Of(site->Foot.x, site->Foot.z);
			for (int cz = middle.Z - 2; cz <= middle.Z + 2; ++cz) for (int cx = middle.X - 2; cx <= middle.X + 2; ++cx)
			{
				World peak(f.Blocks);
				Column& column = peak.Add({ cx, cz });
				column.Data = land.Generate({ cx, cz });
				column.Generated = true;
				for (int z = 0; z < kSectionSize; ++z) for (int x = 0; x < kSectionSize; ++x) for (int y = 40; y < kWorldHeight; ++y)
				{
					const std::string& key = peak.BlockAt({ cx * kSectionSize + x, y, cz * kSectionSize + z }).Key();
					if (key == "longue_vue" || key == "borne" || key == "reliquaire") ++blocks[key];
					flowers += key == "fleur_cime";
					grass += key == "touffe_cime";
					low += (key == "fleur_cime" || key == "touffe_cime") && y < TerraceGenerator::kTreeLine - 16;
				}
			}
			if (blocks["longue_vue"] != 1) std::printf("lookout at %d %d %d: %d lenses, %d stones, %d chests\n", site->Foot.x, site->Foot.y, site->Foot.z, blocks["longue_vue"], blocks["borne"], blocks["reliquaire"]);
			CHECK(blocks["longue_vue"] == 1 && blocks["borne"] >= 1 && blocks["reliquaire"] >= 1);
		}
		std::printf("%d lookouts in 64 squares; around three of them %d peak flowers, %d tufts\n", lookouts, flowers, grass);
		CHECK(lookouts > 5 && flowers > 10 && grass > flowers && low == 0);

		// What the lens shows, the nearest first.
		Atlas atlas;
		atlas.ColorAt = [](int, int) { return glm::vec3(0.5f); };
		atlas.Reveal({ 8.0f, 150.0f, 8.0f }, 20);
		atlas.Update({ 8.0f, 150.0f, 8.0f });
		CHECK(atlas.Count() > 1200 && atlas.Find(0, 0) && !atlas.Find(20, 0));
		for (int i = 0; i < 400; ++i) atlas.Update({ 8.0f, 150.0f, 8.0f });
		CHECK(atlas.Find(20, 0) && atlas.Find(0, -20) && !atlas.Find(21, 0));

		// It lives up there only, goes over two blocks, and spares its rider the falls.
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 5);
		const CreatureKind& kind = *population.Find("toison_cime");
		const std::string country = "Aigue Meadow";
		CHECK(!kind.Likes({ country, 0.0f, 0.0f, 1.0f }) && kind.Likes({ country, 0.0f, 0.0f, 1.0f, false, 140.0f }) && !kind.Likes({ country, 0.0f, 0.0f, 0.0f, false, 140.0f }));
		for (int z = -16; z < 32; ++z) for (int y = 10; y < 12; ++y) world.SetBlock({ 20, y, z }, f.Blocks.Find("schiste"));
		const auto crosses = [&](const char* key)
		{
			Creature& who = population.Add(*population.Find(key), { 17.0f, 10.0f, 16.5f });
			who.Befriend();
			for (int i = 0; i < 300; ++i) population.Update(world, { 27.0f, 10.0f, 16.5f }, nullptr, 0.0f, 1.0f / 60.0f);
			const bool over = who.GetBody().Position.x > 21.0f;
			population.Dismiss(*population.Find(key));
			return over;
		};
		CHECK(crosses("toison_cime") && !crosses("feuilletin"));
		const auto hurt = [&](float saddle, bool sure)
		{
			Player player;
			player.GetBody().Position = { 8.5f, 40.0f, 8.5f };
			if (saddle > 0.0f) CHECK(player.Ride(world, saddle, sure));
			for (int i = 0; i < 240; ++i) player.Update(world, {}, 1.0f / 60.0f);
			return player.Health().Vigour() < 99.0f;
		};
		CHECK(hurt(0.0f, false) && hurt(1.15f, false) && !hurt(1.15f, true));
	}

	void TestPins()
	{
		Pins pins;
		for (int i = 0; i < int(Pins::kMost); ++i) CHECK(pins.Toggle({ i * 100, -50 }, 20.0f));
		CHECK(!pins.Toggle({ 5000, 0 }, 20.0f) && pins.All().size() == Pins::kMost);
		CHECK(pins.Toggle({ 310, -45 }, 20.0f) && pins.All().size() == Pins::kMost - 1);   // the one near there goes
		CHECK(pins.Toggle({ 5000, 0 }, 20.0f) && pins.All().back().Color == 3);           // and leaves its colour
		Pins copy;
		copy.Load(pins.Save());
		CHECK(copy.Save() == pins.Save() && copy.All().back().At == glm::ivec2(5000, 0));
		copy.Load("");
		CHECK(copy.All().empty());
	}

	void TestFold(const Fixture& f)
	{
		const FoldGenerator fold(f.Blocks, 42);
		const BlockId ore = f.Blocks.Find("aurine");
		int land = 0, ores = 0, wrong = 0;
		constexpr int kCells = 16 * kSectionSize * kSectionSize;
		for (int cz = -2; cz < 2; ++cz)
			for (int cx = -2; cx < 2; ++cx)
			{
				const ColumnData column = fold.Generate({ cx, cz });
				for (int k = 0; k < kSectionSize * kSectionSize; ++k)
				{
					const int x = k % kSectionSize, z = k / kSectionSize, ground = fold.GroundHeight(cx * kSectionSize + x, cz * kSectionSize + z);
					const auto at = [&](int h) { return column.Blocks[std::size_t(h >> kSectionBits)]->Ids[std::size_t(CellIndex(x, h & kSectionMask, z))]; };
					land += ground >= 0;
					wrong += (at(0) != kAir && !f.Blocks.Traits(at(0)).Fluid) || (ground >= 0 && at(ground) == kAir);   // nothing under the isles
					for (int y = 1; y < kWorldHeight; ++y) ores += at(y) == ore;
				}
			}
		std::printf("the Upper Fold: %d%% land, %d ores\n", land * 100 / kCells, ores);
		CHECK(wrong == 0 && ores > 20 && land > kCells / 5 && land < kCells * 9 / 10);
	}

	void TestTravel()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_fold";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Fold";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		const auto stones = [](GameSession& session)
		{
			int count = 0;
			const glm::ivec3 at = BlockAt(session.GetPlayer().GetBody().Position);
			for (int y = -6; y <= 6; ++y) for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x) count += session.GetWorld().BlockAt(at + glm::ivec3(x, y, z)).Key() == "pli";
			return count;
		};
		glm::ivec3 mark;
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			mark = BlockAt(session.GetPlayer().GetBody().Position) + glm::ivec3(1, 3, 0);
			session.GetWorld().SetBlock(mark, session.Blocks().Find("vitrail"));
			// What is written stays, whatever the letters.
			session.GetWorld().SetBlock(mark + glm::ivec3(0, 4, 0), session.Blocks().Find("panneau"));
			session.Write(mark + glm::ivec3(0, 4, 0), "Home | 10% = ;, \xC3\xA9t\xC3\xA9");
			session.Travel(1, session.GetPlayer().GetBody().Position, true);
			wait(session);
			CHECK(session.WhichRealm() == 1 && stones(session) == 1);
			session.ShelfAt({ 1, 2, 3 }).Add(*session.Items().Find("schiste"), 5);
			for (int i = 0; i < 90; ++i) session.Update({}, 1.0f / 60.0f);
			CHECK(session.GetPlayer().GetBody().OnGround());
		}
		{
			GameSession session(renderer, options, folder.string());       // saved up there
			wait(session);
			CHECK(session.WhichRealm() == 1 && stones(session) == 1);
			CHECK(session.ShelfAt({ 1, 2, 3 }).CountOf(*session.Items().Find("schiste")) == 5);
			session.Travel(0, session.GetPlayer().GetBody().Position, true);
			wait(session);
			CHECK(session.WhichRealm() == 0 && stones(session) == 1 && session.ShelfAt({ 1, 2, 3 }).IsEmpty());
			session.Travel(1, session.GetPlayer().GetBody().Position, true);
			wait(session);
			CHECK(stones(session) == 1);                                   // the same stone, not another
			session.GetPlayer().GetBody().Position.y = -10.0f;             // off the edge
			session.Update({}, 1.0f / 60.0f);
			CHECK(session.WhichRealm() == 0);
			wait(session);
			CHECK(session.GetPlayer().Health().Vigour() > 90.0f);
			session.Travel(0, glm::vec3(mark), false);
			wait(session);
			CHECK(session.GetWorld().BlockAt(mark).Key() == "vitrail");
			CHECK(session.NoteAt(mark + glm::ivec3(0, 4, 0)) == "Home | 10% = ;, \xC3\xA9t\xC3\xA9");
			session.GetWorld().Break(mark + glm::ivec3(0, 4, 0));
			CHECK(session.NoteAt(mark + glm::ivec3(0, 4, 0)).empty());
		}
		std::filesystem::remove_all(folder);
	}

	void TestSiege(const Fixture& f)
	{
		World world(f.Blocks);
		for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x)
		{
			ColumnBuilder builder({ x, z });
			for (int y = 0; y < 10; ++y) for (int k = 0; k < kSectionSize * kSectionSize; ++k) builder.Set(k % kSectionSize, y, k / kSectionSize, f.Blocks.Find("schiste"));
			Column& column = world.Add({ x, z });
			column.Data = builder.Finish();
			column.Generated = column.Lit = true;
		}
		const glm::ivec3 hearth(8, 10, 8);
		world.SetBlock(hearth, f.Blocks.Find("foyer"));
		for (int x = 4; x <= 12; ++x) for (int y = 10; y < 13; ++y) world.SetBlock({ x, y, 16 }, f.Blocks.Find("appareil"));   // a wall in the way
		TileSet tiles;
		// Nobody keeps it: they put it out. Then someone who strikes each one that comes near.
		for (const bool kept : { false, true })
		{
			Population population(MakeBestiary(tiles), 5);
			population.Appearing = false;
			Siege siege;
			int held = 0;
			siege.OnHeld = [&] { ++held; };
			CHECK(siege.Begin(hearth) && !siege.Begin(hearth));
			const glm::vec3 player = kept ? glm::vec3(10.5f, 10.0f, 8.5f) : glm::vec3(8.5f, 60.0f, 8.5f);
			float time = 0.0f, next = 0.0f;
			int most = 0;
			for (; siege.On() && time < 600.0f; time += 1.0f / 60.0f)
			{
				population.Update(world, player, nullptr, 1.0f, 1.0f / 60.0f);
				siege.Update(world, population, player, 1.0f / 60.0f);
				most = std::max(most, siege.Left());
				if (!kept || (next -= 1.0f / 60.0f) > 0.0f) continue;
				next = 0.5f;
				population.StrikeAround(glm::vec3(hearth) + 0.5f, 5.0f, 14.0f);
				if (int(time) % 20 == 0) population.StrikeAround(glm::vec3(hearth) + 0.5f, 26.0f, 14.0f);   // and those that keep away
			}
			std::printf("raid %s: %.0f s, wave %d, hearth %.0f%%, at most %d\n", kept ? "held" : "left alone", time, siege.Wave(), siege.Hearth() * 100.0f, most);
			CHECK(!siege.On() && held == (kept ? 1 : 0) && (siege.Hearth() > 0.0f) == kept && most >= 4 && time < 400.0f);
			int left = 0;
			population.EachOne([&](Creature& who, const CreatureKind&) { left += who.Assails != nullptr; });
			CHECK(left == 0);
		}
		// Whoever goes away gives it up.
		Population population(MakeBestiary(tiles), 5);
		population.Appearing = false;
		Siege siege;
		siege.Begin(hearth);
		for (int i = 0; i < 600; ++i) siege.Update(world, population, glm::vec3(hearth), 1.0f / 60.0f);
		CHECK(siege.Wave() == 1 && population.Count() == 4);
		siege.Update(world, population, glm::vec3(hearth) + glm::vec3(80.0f, 0.0f, 0.0f), 1.0f / 60.0f);
		CHECK(!siege.On() && population.Count() == 0);
	}

	void TestLodgings(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		const auto put = [&](const glm::ivec3& at, const char* key, std::uint8_t meta = 0) { CHECK(world.SetBlock(at, f.Blocks.Find(key), meta)); };
		// A room of five by four, three high.
		for (int y = 10; y <= 13; ++y) for (int z = 4; z <= 9; ++z) for (int x = 4; x <= 10; ++x)
			if (y == 13 || x == 4 || x == 10 || z == 4 || z == 9) put({ x, y, z }, "planches");
		const glm::ivec3 sign(6, 10, 6), chest(9, 10, 8);
		put(sign, "enseigne");
		using Lack = Room::Lack;
		CHECK(Lodgings::Survey(world, sign).Lacks == Lack::Door && Lodgings::Survey(world, sign).Cells == 60);
		put({ 7, 10, 4 }, "porte", 2);
		put({ 7, 11, 4 }, "porte", 10);
		CHECK(Lodgings::Survey(world, sign).Lacks == Lack::Bed);
		put({ 9, 10, 5 }, "lit", 2);
		put({ 9, 10, 6 }, "lit", 10);
		CHECK(Lodgings::Survey(world, sign).Lacks == Lack::Light);
		put({ 5, 10, 8 }, "lampion");
		put(chest, "rangement");
		// A roof of thin layers is a roof; a chair under a hole is not.
		put({ 8, 13, 7 }, "couche_ocrelle");
		CHECK(Lodgings::Survey(world, sign).Lacks == Lack::Nothing);
		put({ 8, 13, 7 }, "chaise");
		CHECK(Lodgings::Survey(world, sign).Lacks == Lack::Walls);
		put({ 8, 13, 7 }, "planches");
		const Room room = Lodgings::Survey(world, sign);
		CHECK(room.Lacks == Lack::Nothing && room.Chest == chest && std::string(Lodgings::Trades()[room.Does].Key) == "fermier");
		put({ 8, 10, 8 }, "enseigne");
		CHECK(Lodgings::Survey(world, sign).Lacks == Lack::Shared);
		world.SetBlock({ 8, 10, 8 }, kAir);
		put({ 5, 10, 5 }, "foyer");
		CHECK(std::string(Lodgings::Trades()[Lodgings::Survey(world, sign).Does].Key) == "forgeron");

		Inventory store;
		int moved = 0;
		std::string told;
		const auto wire = [&](Lodgings& homes)
		{
			homes.ChestAt = [&](const glm::ivec3& at) { return at == chest ? &store : nullptr; };
			homes.Tells = [&](const std::string& what) { told = what; };
			homes.OnMovedIn = [&] { ++moved; };
		};
		Lodgings homes;
		wire(homes);
		homes.Notice(sign);
		const glm::vec3 near(7.5f, 10.0f, -4.5f);
		const CreatureKind& kind = *population.Find("locataire");
		const auto run = [&](Lodgings& which, int seconds, int day) { for (int i = 0; i < seconds; ++i) { which.Update(world, population, f.Items, near, day, 1.01f); for (int k = 0; k < 10; ++k) population.Update(world, near, nullptr, 0.0f, 0.1f); } };
		run(homes, 20, 3);
		CHECK(homes.Lodgers() == 0 && homes.Say(world, sign) == "A good room. A Smith will come soon");
		run(homes, 25, 3);
		CHECK(homes.Lodgers() == 1 && moved == 1 && told == "A Smith moved in" && population.CountOf(kind) == 1 && homes.TitleOf(sign) == "Smith");
		run(homes, 120, 3);
		CHECK(population.CountOf(kind) == 1 && store.IsEmpty());
		const Creature* who = nullptr;
		population.EachOne([&](Creature& one, const CreatureKind& of) { if (&of == &kind) who = &one; });
		CHECK(who && homes.SignOf(*who) == sign);
		if (who) { const glm::vec3 at = who->GetBody().Position; CHECK(at.x > 5.0f && at.x < 10.0f && at.z > 5.0f && at.z < 9.0f && at.y < 11.0f); }

		// A gift a day, three at most.
		run(homes, 2, 4);
		const Item& iron = *f.Items.Find("eclat_ferrane");
		CHECK(store.CountOf(iron) == 2);
		run(homes, 2, 20);
		CHECK(store.CountOf(iron) == 8);

		// Three deals, one more every four trades, six in the end.
		CHECK(homes.Offers(sign, f.Items).size() == 3 && homes.UntilMore(sign) == 4);
		for (int i = 0; i < 4; ++i) homes.Traded(sign);
		CHECK(homes.Offers(sign, f.Items).size() == 4);
		Inventory bag;
		bag.Add(iron, 6);
		CHECK(RecipeBook::Make(*homes.Offers(sign, f.Items).front(), bag) && bag.CountOf(*f.Items.Find("plaque_ferrane")) == 2 && bag.CountOf(iron) == 0);

		// Kept with the world.
		Lodgings again;
		wire(again);
		again.Load(homes.Save());
		CHECK(again.Lodgers() == 1 && again.Offers(sign, f.Items).size() == 4 && again.Save() == homes.Save());
		for (int i = 0; i < 20; ++i) again.Traded(sign);
		CHECK(again.Offers(sign, f.Items).size() == 6 && again.UntilMore(sign) == 0);

		// A hole in the wall: it leaves after a while, and comes back once that is mended.
		world.SetBlock({ 4, 11, 7 }, kAir);
		CHECK(homes.Say(world, sign) == "This room is open somewhere, or too big");
		run(homes, 10, 20);
		CHECK(homes.Lodgers() == 1);
		run(homes, 20, 20);
		CHECK(homes.Lodgers() == 0 && population.CountOf(kind) == 0);
		put({ 4, 11, 7 }, "planches");
		run(homes, 45, 20);
		CHECK(homes.Lodgers() == 1 && moved == 2);
		world.SetBlock(sign, kAir);
		run(homes, 2, 20);
		CHECK(homes.Lodgers() == 0 && population.CountOf(kind) == 0 && homes.Save().empty());

		// Every trade: its things exist, and nothing comes out of going round in one house.
		Lodgings all;
		int count = 0;
		for (const Trade& trade : Lodgings::Trades())
		{
			const glm::ivec3 at(count++, 0, 0);
			all.Load("0 0 0 " + std::string(trade.Key) + " 99 0");
			const auto deals = all.Offers({ 0, 0, 0 }, f.Items);
			CHECK(deals.size() == 6 && f.Items.Find(trade.Gift) != nullptr);
			for (const Recipe* one : deals) for (const Recipe* two : deals)
				if (one->Result == two->Pile[0].What && two->Result == one->Pile[0].What) CHECK(one->Count * two->Count <= one->Pile[0].Count * two->Pile[0].Count);
		}
		CHECK(count == 8);

		// Three of them make a village; the nearest sign is the one to defend.
		all.Load("0 10 0 fermier 0 0 10 10 0 garde 0 0 20 10 0 - 0 0");
		CHECK(all.Lodgers() == 2 && !all.Village(world, { 9.0f, 10.0f, 0.0f }, 40.0f));
		all.Load("0 10 0 fermier 0 0 10 10 0 garde 0 0 20 10 0 conteur 0 0");
		CHECK(all.Village(world, { 9.0f, 10.0f, 0.0f }, 40.0f) == glm::ivec3(10, 10, 0) && !all.Village(world, { 90.0f, 10.0f, 0.0f }, 40.0f));

		// The Guard stands before its door, and brings down what comes near.
		put(sign, "enseigne");
		put({ 5, 10, 5 }, "ratelier");
		CHECK(Lodgings::Survey(world, sign).Entrance.z == 4 && Lodgings::Survey(world, sign).Entrance.x == 7);
		Lodgings watch;
		wire(watch);
		watch.Notice(sign);
		run(watch, 45, 20);
		const CreatureKind& guard = *population.Find("garde");
		CHECK(watch.TitleOf(sign) == "Guard" && population.CountOf(guard) == 1);
		glm::vec3 post(0.0f);
		population.EachOne([&](Creature& one, const CreatureKind& of) { if (&of == &guard) post = one.Home; });
		CHECK(post.z < 4.0f && post.z > 0.0f && std::abs(post.x - 7.5f) < 1.0f);
		const CreatureKind& bad = *population.Find("grisou");
		int fell = 0;
		population.OnDown = [&](const CreatureKind& of) { fell += &of == &bad; };
		population.Add(bad, post + glm::vec3(6.0f, 0.2f, -5.0f));
		population.Add(*population.Find("feuilletin"), post + glm::vec3(-4.0f, 0.2f, -3.0f));
		float took = 0.0f;
		for (; took < 60.0f && !fell; took += 1.0f / 60.0f) population.Update(world, near + glm::vec3(0.0f, 0.0f, -8.0f), nullptr, 1.0f, 1.0f / 60.0f);
		std::printf("a Guard brings one down in %.0f s\n", took);
		CHECK(fell == 1 && population.CountOf(*population.Find("feuilletin")) == 1);   // and leaves the others alone
		run(watch, 20, 20);
		population.EachOne([&](Creature& one, const CreatureKind& of) { if (&of == &guard) CHECK(glm::length(one.GetBody().Position - post) < 9.0f); });
	}

	// Every way to make or trade a thing, and the seconds it takes to gather the rest. Nothing may be had by going
	// round between recipes and traders: prices would then fall without end.
	void TestPrices(const Fixture& f)
	{
		RecipeBook book(f.Items);
		RegisterGameRecipes(book);
		std::vector<Recipe> made, traded;
		for (const Recipe& recipe : book.All()) (recipe.Where == Station::Trade ? traded : made).push_back(recipe);
		Lodgings homes;
		for (const Trade& trade : Lodgings::Trades())
		{
			homes.Load("0 0 0 " + std::string(trade.Key) + " 99 0");
			for (const Recipe* deal : homes.Offers({ 0, 0, 0 }, f.Items)) traded.push_back(*deal);
		}
		// What is found, dug, caught or left by a creature: seconds for one, about.
		static const std::pair<const char*, float> found[] = {
			{ "schiste", 1 }, { "ocrelle", 1 }, { "rosepierre", 1 }, { "nacre", 2 }, { "poudrelle", 1 }, { "bleuargile", 2 }, { "terreau", 1 }, { "givrine", 1 }, { "lamellier", 3 }, { "lamelles", 1 }, { "flutier", 2 },
			{ "bulbe", 6 }, { "plumeau", 8 }, { "fougere_givre", 8 }, { "fleur_cendre", 8 }, { "bouton_spore", 8 }, { "clochelume", 3 }, { "algue", 4 }, { "eclat_braisite", 5 }, { "eclat_ferrane", 8 }, { "eclat_verdine", 25 }, { "eclat_luminelle", 12 }, { "eclat_aurine", 40 }, { "eclat_creux", 20 }, { "os", 6 }, { "ambre", 20 }, { "sable_os", 2 }, { "eclat_cobalt", 40 }, { "eclat_sel", 15 },
			{ "echo", 240 }, { "feuillet", 10 }, { "nectar", 12 }, { "epi_thermelle", 6 }, { "gousse_perlune", 12 }, { "racine_rouge", 10 }, { "courge_fruit", 10 }, { "piment_feu", 10 }, { "baie_givre", 10 }, { "spore_douce", 20 }, { "bouton_spore", 8 },
			{ "chapeau", 6 }, { "raie_schiste", 25 }, { "corallin", 25 }, { "givrelle", 25 }, { "anguille", 40 }, { "aveugline", 40 }, { "voilefin", 40 }, { "plume", 40 }, { "soie_pli", 90 }, { "fourrure_givre", 30 }, { "toison", 20 }, { "fleur_cime", 10 }, { "touffe_cime", 2 }, { "ecaille_braise", 30 }, { "fleur_verre", 15 },
			{ "perle", 60 }, { "nageoire", 40 }, { "dent_mer", 60 }, { "poussiere_etoile", 90 }, { "noyau_elite", 150 }, { "coeur_strate", 150 }, { "noyau_ardent", 150 }, { "voix_creuse", 150 }, { "noyau_geode", 150 }, { "eclat_couronne", 200 }, { "coeur_four", 200 } };
		std::map<const Item*, float> alone, along;
		for (const auto& [key, seconds] : found) { const Item* item = f.Items.Find(key); CHECK(item != nullptr); if (item) alone[item] = along[item] = seconds; }
		const auto settle = [](std::map<const Item*, float>& price, const std::vector<const std::vector<Recipe>*>& ways)
		{
			for (int round = 0; round < 60; ++round)
			{
				bool moved = false;
				for (const auto* list : ways) for (const Recipe& recipe : *list)
				{
					float sum = 0.5f;
					bool can = true;
					for (const Layer& layer : recipe.Pile) if (const auto known = price.find(layer.What); known != price.end()) sum += known->second * float(layer.Count); else can = false;
					if (!can) continue;
					const auto [at, added] = price.emplace(recipe.Result, 1e9f);
					if (sum / float(recipe.Count) < at->second * 0.999f) { at->second = sum / float(recipe.Count); moved = true; }
				}
				if (!moved) return round;
			}
			return 60;
		};
		const int first = settle(alone, { &made }), then = settle(along, { &made, &traded });
		CHECK(first < 60 && then < 60);
		for (const auto& [item, cost] : along)
		{
			const auto before = alone.find(item);
			if (before == alone.end()) continue;
			CHECK(cost > before->second * 0.45f);   // a trader spares time, not the game
		}
		for (const Recipe& recipe : made) CHECK(alone.contains(recipe.Result));   // nothing asks for what cannot be had
		for (const Recipe& deal : traded)
		{
			float asked = 0.0f;
			for (const Layer& layer : deal.Pile) asked += alone.contains(layer.What) ? alone[layer.What] * float(layer.Count) : 0.0f;
			const float given = alone.contains(deal.Result) ? alone[deal.Result] * float(deal.Count) : 0.0f;
			// Never more than was asked: with that, no round of trades can pay.
			if (given > asked * 1.0001f) std::printf("  gives too much: %s\n", deal.Result->Name().c_str());
			CHECK(given <= asked * 1.0001f);
		}
	}

	// The Duskrunner: it comes from afar at night, bites who stays, not who steps aside, and the morning ends it.
	void TestNight(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		const float dt = 1.0f / 60.0f;
		const auto meet = [&](bool aside, float night, float& nearest)
		{
			Population creatures(MakeBestiary(tiles), 5);
			creatures.Appearing = false;
			Creature& runner = creatures.Add(*creatures.Find("coureur"), { 2.5f, 10.0f, -8.5f });
			glm::vec3 me(16.5f, 10.0f, 22.5f);
			float harm = 0.0f, dodge = 0.0f;
			nearest = 99.0f;
			for (int i = 0; i < 60 * 40; ++i)
			{
				Vitals prey;
				creatures.Update(world, me, &prey, night, dt);
				if (creatures.CountOf(*creatures.Find("coureur")) == 0) break;
				harm += Vitals::kFull - prey.Vigour();
				const glm::vec3 to = runner.GetBody().Position - me;
				nearest = std::min(nearest, glm::length(to));
				// Seen in the air: three steps to the side.
				if (aside && runner.GetBody().Velocity.y > 5.0f && dodge <= 0.0f) dodge = 0.7f;
				if ((dodge -= dt) > 0.0f) me += glm::normalize(glm::vec3(to.z, 0.0f, -to.x)) * 5.5f * dt;
			}
			return harm;
		};
		float nearest = 0.0f;
		const float still = meet(false, 1.0f, nearest);
		CHECK(still >= 27.0f && still <= 120.0f && nearest < 1.5f);
		const float moving = meet(true, 1.0f, nearest);
		CHECK(moving < still * 0.5f);
		CHECK(meet(false, 0.0f, nearest) == 0.0f);
		std::printf("a Duskrunner in 40 s: %.0f taken standing, %.0f stepping aside\n", still, moving);
	}

	// The shield: from the belt, sword in hand. A share of what comes from the front; all of it when raised just in time.
	void TestShield(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const float dt = 1.0f / 60.0f;
		const glm::vec3 stand(16.5f, 10.0f, 16.5f), before = stand + glm::vec3(0.0f, 0.0f, -2.0f), behind = stand + glm::vec3(0.0f, 0.0f, 2.0f);
		PlayerIntent up;
		up.Use = true;
		// What a blow of 20 costs after holding it up that long.
		const auto cost = [&](const char* held, const char* belt, float seconds, const glm::vec3& from, bool twice = false)
		{
			Player player;
			player.GetBody().Position = stand;
			if (*held) player.Bag().Add(*f.Items.Find(held), 1);
			if (*belt) player.Bag().Add(*f.Items.Find(belt), 1);
			player.Update(world, {}, dt);
			if (twice) { player.Update(world, up, dt); player.Update(world, {}, dt); }
			for (float t = 0.0f; t < seconds; t += dt) player.Update(world, up, dt);
			player.Health().Blow(from, 20.0f);
			return Vitals::kFull - player.Health().Vigour();
		};
		const auto near = [](float a, float b) { return std::abs(a - b) < 0.05f; };
		CHECK(near(cost("lame_ferrane", "bouclier_bois", 1.0f, before), 10.0f));
		CHECK(near(cost("bouclier_ferrane", "", 1.0f, before), 7.0f));
		CHECK(near(cost("lame_ferrane", "bouclier_bois", 1.0f, behind), 20.0f));
		CHECK(near(cost("lame_ferrane", "bouclier_bois", 0.1f, before), 0.0f));            // just in time
		CHECK(near(cost("lame_ferrane", "bouclier_bois", 0.1f, before, true), 10.0f));     // not by shaking it
		CHECK(near(cost("lame_ferrane", "bouclier_bois", 0.0f, before), 20.0f));
		CHECK(near(cost("lame_ferrane", "", 1.0f, before), 20.0f));
		CHECK(near(cost("burin_ferrane", "bouclier_bois", 1.0f, before), 20.0f));          // both hands on a pickaxe

		// It slows one down, and a blow with the sword lowers it. What it took is told once.
		Player player;
		player.GetBody().Position = stand;
		player.Bag().Add(*f.Items.Find("lame_ferrane"), 1);
		player.Bag().Add(*f.Items.Find("bouclier_bois"), 1);
		const auto walk = [&](bool guard) { const float from = player.GetBody().Position.x; for (int i = 0; i < 60; ++i) { PlayerIntent go; go.Walk = { i < 60 ? 1.0f : 0.0f, 0.0f }; go.Use = guard; player.Update(world, go, dt); } return player.GetBody().Position.x - from; };
		const float free = walk(false), slow = walk(true);
		CHECK(slow < free * 0.75f && player.Raised() == f.Items.Find("bouclier_bois"));
		player.Health().Blow(player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.0f), 8.0f);
		CHECK(player.Health().TakeCaught().Harm == 8.0f && player.Health().TakeCaught().Harm == 0.0f);
		PlayerIntent both = up;
		both.Break = true;
		player.Update(world, both, dt);
		CHECK(!player.Raised());

		// Parried, a creature reels: it does nothing for a while. A great one is hardly held.
		TileSet tiles;
		Population creatures(MakeBestiary(tiles), 5);
		creatures.Appearing = false;
		Creature& runner = creatures.Add(*creatures.Find("coureur"), before);
		CHECK(creatures.Daze(before, stand, 1.6f) == &runner && runner.Dazed());
		Vitals prey;
		for (int i = 0; i < 80; ++i) creatures.Update(world, stand, &prey, 1.0f, dt);
		CHECK(prey.Vigour() == 100.0f && runner.Dazed());
		for (int i = 0; i < 30; ++i) creatures.Update(world, stand, &prey, 1.0f, dt);
		CHECK(!runner.Dazed() && creatures.Daze(stand + glm::vec3(30.0f, 0.0f, 0.0f), stand, 1.0f) == nullptr);
	}

	// Runes: where they go, what they do, and that nothing of it is lost by a save, a chest or a recipe.
	void TestRunes(const Fixture& f)
	{
		const auto item = [&](const char* key) -> const Item& { return *f.Items.Find(key); };
		const auto rune = [&](const char* key) -> const Rune& { return dynamic_cast<const Rune&>(item(key)); };
		for (const char* key : GameRunes()) CHECK(dynamic_cast<const Rune*>(f.Items.Find(key)) != nullptr);

		Inventory bag;
		bag.Add(item("lame_ferrane"), 1);
		bag.Add(item("rune_feu"), 1);
		bag.Add(item("rune_gel"), 1);
		bag.Add(item("rune_creuse"), 1);
		CHECK(Rune::For(bag, 0).size() == 2 && !Rune::Set(bag, 0, rune("rune_creuse")));      // that one is for tools
		CHECK(!Rune::Set(bag, 0, rune("rune_vive")));                                         // not in the bag
		CHECK(Rune::Set(bag, 0, rune("rune_feu")) && bag.At(0).Set == &rune("rune_feu") && bag.CountOf(item("rune_feu")) == 0);
		CHECK(Rune::Set(bag, 0, rune("rune_gel")) && bag.At(0).Runes().Chill > 0.0f && bag.CountOf(item("rune_feu")) == 1);   // the old one comes back
		Inventory copy;
		copy.Load(bag.Save(), f.Items);
		CHECK(copy.Save() == bag.Save() && copy.At(0).Set == &rune("rune_gel"));
		copy.Load("lame_ferrane:1:3;lame_ferrane:1:3:2;lame_ferrane:1:3:2:planches", f.Items);   // older saves, and nonsense
		CHECK(copy.At(0).Wear == 3 && copy.At(1).Temper == 2 && !copy.At(0).Set && !copy.At(1).Set && !copy.At(2).Set);

		// It lasts longer, and a better shield keeps what the old one had.
		Inventory made;
		made.Add(item("bouclier_bois"), 1);
		made.Add(item("rune_durable"), 1);
		made.Add(item("plaque_ferrane"), 4);
		const int before = made.At(0).Lifetime();
		CHECK(Rune::Set(made, 0, rune("rune_durable")) && made.At(0).Lifetime() > before * 3 / 2);
		made.Harden(0);
		RecipeBook book(f.Items);
		RegisterGameRecipes(book);
		for (const Recipe& recipe : book.All()) if (recipe.Result == &item("bouclier_ferrane") && recipe.Where == Station::Press) CHECK(RecipeBook::Make(recipe, made));
		const ItemStack* shield = made.Last(item("bouclier_ferrane"));
		CHECK(shield && shield->Temper == 1 && shield->Set == &rune("rune_durable"));

		// A tool digs faster with its own.
		World world(f.Blocks);
		Flatland(world, f);
		const auto dig = [&](bool with)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
			player.Pitch = -1.5f;
			player.Bag().Add(item("burin_ocrelle"), 1);
			player.Bag().Add(item("rune_creuse"), 1);
			if (with) CHECK(Rune::Set(player.Bag(), 0, rune("rune_creuse")));
			PlayerIntent down;
			down.Break = true;
			for (int i = 0; i < 6; ++i) player.Update(world, down, 1.0f / 240.0f);
			return player.BreakProgress();
		};
		const float plain = dig(false), quick = dig(true);
		CHECK(plain > 0.0f && std::abs(quick / plain - 1.4f) < 0.05f);

		// A blow that comes 0.3 s after it is up is parried with the Parry Rune only.
		const auto parried = [&](bool with)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
			player.Bag().Add(item("bouclier_bois"), 1);
			player.Bag().Add(item("rune_parade"), 1);
			if (with) Rune::Set(player.Bag(), 0, rune("rune_parade"));
			PlayerIntent up;
			up.Use = true;
			for (int i = 0; i < 18; ++i) player.Update(world, up, 1.0f / 60.0f);
			player.Health().Blow(player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.0f), 10.0f);
			return player.Health().TakeCaught().Parried;
		};
		CHECK(!parried(false) && parried(true));
	}

	void TestPaint(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
		player.Bag() = {};
		const Item& brush = *f.Items.Find("pinceau");
		player.Bag().Add(brush, 1);
		// Looks at what stands before it, and uses the brush once.
		const auto use = [&](bool stoops)
		{
			PlayerIntent intent;
			for (int i = 0; i < 30; ++i) player.Update(world, intent, 1.0f / 60.0f);
			player.GetBody().Position = { 8.5f, 10.0f, 8.5f };
			player.Yaw = 0.0f;
			player.Pitch = -0.35f;
			intent.Use = true;
			intent.Dive = stoops;
			player.Update(world, intent, 1.0f / 60.0f);
		};
		const glm::ivec3 at(8, 10, 6);
		const auto color = [&] { return dynamic_cast<const Paintable&>(world.BlockAt(at)).ColorOf(world.GetMeta(at)); };
		player.Pitch = 1.2f;
		CHECK(player.Bag().Held().Wear == 0 && brush.Dot(0) != brush.Dot(1));
		for (const char* key : { "enduit_blanc", "verre_blanc", "escalier_enduit", "dalle_enduit", "carpette" })
		{
			// A shape of its own is not lost.
			const std::uint8_t shape = std::string(key) == "escalier_enduit" ? 5 : 0;
			world.SetBlock(at, f.Blocks.Find(key), shape);
			CHECK(color() == 0);
			player.Bag().Mark(0, 6);
			dynamic_cast<const Paintable&>(world.BlockAt(at)).Paint(world, at, 6);
			CHECK(color() == 6);
			if (shape) CHECK((world.GetMeta(at) & 15) == shape);
			BoxList boxes = world.BoxesAt(at);
			CHECK(boxes.begin() != boxes.end());
		}
		// By hand, on a wall.
		world.SetBlock(at, f.Blocks.Find("enduit_blanc"));
		player.Bag().Mark(0, 2);
		use(false);
		CHECK(world.GetBlock(at) == f.Blocks.Find("enduit_rouge"));
		world.SetBlock(at, f.Blocks.Find("enduit_violet"));
		use(true);
		CHECK(player.Bag().Held().Wear == 7 && world.GetBlock(at) == f.Blocks.Find("enduit_violet"));
		world.SetBlock(at, f.Blocks.Find("schiste"));
		use(false);
		CHECK(player.Bag().Held().Wear == 0 && world.GetBlock(at) == f.Blocks.Find("schiste"));   // round again
		player.Bag().Mark(0, 5);
		const ItemStack kept = ItemStack::Load(player.Bag().Held().Save(), f.Items);
		CHECK(kept.What == &brush && kept.Wear == 5);
		TileSet tiles;
		BlockRegistry again;
		RegisterGameBlocks(again);
		again.Freeze(tiles);
		std::set<std::uint16_t> looks;
		for (int i = 0; i < Paintable::kColors; ++i) looks.insert(again.Get(again.Find("carpette")).BoxTile(0, 0, std::uint8_t(i << 4)));
		CHECK(looks.size() == 8);
	}

	void TestUnfired(const Fixture& f)
	{
		TileSet tiles;
		const float dt = 1.0f / 60.0f;
		// Someone who goes round it and strikes; `frost`: also with something cold, once it is hot.
		const auto fight = [&](bool frost, float most, float& left, float& harm)
		{
			World world(f.Blocks);
			Flatland(world, f);
			Population creatures(MakeBestiary(tiles), 21);
			creatures.Appearing = false;
			Volley volley(tiles);
			int lumps = 0;
			creatures.Shoots = [&](const glm::vec3& from, const glm::vec3& velocity, const Shot& shot) { ++lumps; volley.Throw(from, velocity, shot, true); };
			Body mine;
			Vitals prey;
			volley.Quarry = &mine;
			volley.OnWound = [&](const Shot& shot, float share, const glm::vec3& from) { prey.Blow(from, shot.Harm * share); };
			Drop fell;
			creatures.OnFell = [&](const Drop& drop) { if (drop.Item == "coeur_four") fell = drop; };
			Creature& boss = creatures.Add(*creatures.Find("cru"), { 8.5f, 10.5f, 8.5f });
			Shot cold;
			cold.Chill = 3.0f;
			float time = 0.0f;
			harm = 0.0f;
			for (int i = 0; time < most && fell.Item.empty(); ++i, time += dt)
			{
				const float around = frost ? time * 0.5f : 0.0f;   // the lumps only find who stays there
				const glm::vec3 me(8.5f + 9.0f * std::sin(around), 10.0f, 8.5f + 9.0f * std::cos(around));
				mine.Position = me;
				creatures.Update(world, me, &prey, 0.5f, dt);
				volley.Update(world, creatures, dt);
				harm += Vitals::kFull - prey.Vigour();
				prey = Vitals();
				if (!creatures.Great()) break;
				if (frost && i % 60 == 0) boss.Met(cold);
				if (i % 24 == 0) creatures.Strike(boss, 20.0f, me);
			}
			left = creatures.Great() ? boss.Greatness() : 0.0f;
			if (left == 0.0f) CHECK(fell.Item == "coeur_four" && fell.Count >= 5);
			if (!frost) CHECK(lumps >= 18);
			return time;
		};
		float left = 1.0f, harm = 0.0f;
		const float plain = fight(false, 240.0f, left, harm);
		std::printf("the Unfired: beaten in %.0f s, %.0f taken\n", plain, harm);
		CHECK(left == 0.0f && plain > 20.0f && harm > 10.0f);
		const float cold = fight(true, 240.0f, left, harm);
		std::printf("the Unfired with frost: %.0f s, %.0f taken\n", cold, harm);
		CHECK(left == 0.0f && cold < plain * 0.8f && harm < 10.0f);
		std::vector<BodyPart> parts;
		Population(MakeBestiary(tiles), 1).Find("cru")->Make()->Build(parts);
		CHECK(parts.size() >= 14 && parts.size() <= 40);
	}

	void TestKiln(const Fixture& f)
	{
		const KilnGenerator kiln(f.Blocks, 42);
		const BlockId ore = f.Blocks.Find("cobalt"), molten = f.Blocks.Find("verre_fondu");
		int land = 0, sea = 0, pillars = 0, ores = 0, wrong = 0, jars = 0;
		std::map<std::string, int> countries;
		constexpr int kCells = 64 * kSectionSize * kSectionSize;
		for (int cz = -4; cz < 4; ++cz)
			for (int cx = -4; cx < 4; ++cx)
			{
				const ColumnData column = kiln.Generate({ cx, cz });
				for (int k = 0; k < kSectionSize * kSectionSize; ++k)
				{
					const int x = k % kSectionSize, z = k / kSectionSize, wx = cx * kSectionSize + x, wz = cz * kSectionSize + z, ground = kiln.GroundHeight(wx, wz);
					const auto at = [&](int h) { return column.Blocks[std::size_t(h >> kSectionBits)]->Ids[std::size_t(CellIndex(x, h & kSectionMask, z))]; };
					++countries[kiln.BiomeAt(wx, wz).Name];
					pillars += ground < 0;
					sea += ground >= 0 && ground < KilnGenerator::kGlass;
					land += ground >= KilnGenerator::kGlass;
					wrong += at(0) == kAir || !f.Blocks.Traits(at(KilnGenerator::kTop)).Solid || (ground >= 0 && !f.Blocks.Traits(at(ground)).Solid);
					wrong += ground >= 0 && ground < KilnGenerator::kGlass && at(ground + 1) != molten;
					for (int y = 1; y < kWorldHeight; ++y) { ores += at(y) == ore; jars += f.Blocks.Get(at(y)).Key() == "jarre"; }
				}
			}
		std::printf("the Kiln: %d%% land, %d%% molten glass, %d%% pillars, %d ores, %d jars, %d countries\n", land * 100 / kCells, sea * 100 / kCells, pillars * 100 / kCells, ores, jars, int(countries.size()));
		CHECK(wrong == 0 && ores > 100 && jars > 4 && countries.size() == 2);
		CHECK(land > kCells * 3 / 10 && sea > kCells / 10 && sea < kCells * 6 / 10 && pillars < kCells / 4);
	}

	void TestMolten(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId molten = f.Blocks.Find("verre_fondu"), glass = f.Blocks.Find("vitrail"), water = f.Blocks.Find("eau");
		const auto run = [&](float seconds) { for (float t = 0.0f; t < seconds; t += 0.05f) world.Advance(0.05f); };
		// It flows, more slowly than water, and sets where they meet.
		world.SetBlock({ 4, 10, 4 }, molten);
		run(1.0f);
		CHECK(world.GetBlock({ 5, 10, 4 }) == molten && world.GetBlock({ 7, 10, 4 }) == kAir);
		run(8.0f);
		CHECK(world.GetBlock({ 8, 10, 4 }) == molten);
		world.SetBlock({ 12, 10, 4 }, water);
		run(12.0f);
		int set = 0, touching = 0;
		for (int x = -8; x < 24; ++x) for (int z = -8; z < 20; ++z)
		{
			set += world.GetBlock({ x, 10, z }) == glass;
			for (const Face side : { Face::East, Face::South }) touching += (world.TraitsAt({ x, 10, z }).Hot && world.GetBlock(glm::ivec3(x, 10, z) + FaceNormal(side)) == water) || (world.GetBlock({ x, 10, z }) == water && world.TraitsAt(glm::ivec3(x, 10, z) + FaceNormal(side)).Hot);
		}
		CHECK(set > 0 && touching == 0);
		CHECK(!MoltenBlock::Harden(world, { 0, 30, 0 }) && MoltenBlock::Harden(world, { 4, 10, 4 }) && world.GetBlock({ 4, 10, 4 }) == glass);

		// Those of the Terraces burn in it; those of the Kiln do not mind.
		World pool(f.Blocks);
		Flatland(pool, f);
		for (int z = 2; z < 14; ++z) for (int x = 2; x < 14; ++x) for (int y = 7; y < 10; ++y) pool.SetBlock({ x, y, z }, molten);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 5);
		population.Appearing = false;
		Creature& there = population.Add(*population.Find("potelin"), { 6.5f, 8.0f, 6.5f });
		population.Add(*population.Find("feuilletin"), { 10.5f, 8.0f, 10.5f });
		for (int i = 0; i < 300; ++i) population.Update(pool, { 8.0f, 40.0f, 8.0f }, nullptr, 0.0f, 1.0f / 60.0f);
		CHECK(population.Count() == 1 && there.Alive());

		// The three pieces of cobalt together, or the potion.
		Armour::Suit suit{};
		int worn = 0;
		for (const char* part : { "casque_cobalt", "jambieres_cobalt", "bottes_cobalt" }) { CHECK(!Armour::Sum(suit).Fireproof); suit[std::size_t(worn++)] = { f.Items.Find(part), 1, 0 }; }
		CHECK(Armour::Sum(suit).Fireproof);

		// They hunt whoever is near, and strike.
		for (const char* key : { "verrin", "chauffeur" })
		{
			World floor(f.Blocks);
			Flatland(floor, f);
			Population hunters(MakeBestiary(tiles), 9);
			hunters.Appearing = false;
			int shots = 0;
			hunters.Shoots = [&](const glm::vec3&, const glm::vec3&, const Shot&) { ++shots; };
			hunters.Add(*hunters.Find(key), { 2.5f, 10.0f, 2.5f });
			Vitals prey;
			for (int i = 0; i < 900; ++i) hunters.Update(floor, { 12.5f, 10.0f, 12.5f }, &prey, 0.5f, 1.0f / 60.0f);
			CHECK(std::string(key) == "verrin" ? prey.Vigour() < Vitals::kFull : shots >= 6 && shots % 3 == 0);
		}
	}

	// Down there and back, with what was left in each world, over a save.
	void TestKilnTrip()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_kiln";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Kiln";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		const auto gates = [](GameSession& session)
		{
			int count = 0;
			const glm::ivec3 at = BlockAt(session.GetPlayer().GetBody().Position);
			for (int y = -6; y <= 6; ++y) for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x) count += session.GetWorld().BlockAt(at + glm::ivec3(x, y, z)).Key() == "four";
			return count;
		};
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			session.ShelfAt({ 1, 2, 3 }).Add(*session.Items().Find("planches"), 7);
			session.Travel(2, session.GetPlayer().GetBody().Position, true);
			wait(session);
			CHECK(session.WhichRealm() == 2 && gates(session) == 1);
			session.GetPlayer().Flying = false;
			for (int i = 0; i < 120; ++i) session.Update({}, 1.0f / 60.0f);
			CHECK(session.GetPlayer().GetBody().OnGround() && !session.GetPlayer().GetBody().InHot());
			session.ShelfAt({ 1, 2, 3 }).Add(*session.Items().Find("schiste"), 5);
			session.NameWay({ 4, 40, 4 }, "Deep");
		}
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			CHECK(session.WhichRealm() == 2 && gates(session) == 1 && session.Ways().size() == 1);
			CHECK(session.ShelfAt({ 1, 2, 3 }).CountOf(*session.Items().Find("schiste")) == 5);
			session.Travel(0, session.GetPlayer().GetBody().Position, true);
			wait(session);
			CHECK(session.WhichRealm() == 0 && gates(session) == 1 && session.Ways().empty());
			CHECK(session.ShelfAt({ 1, 2, 3 }).CountOf(*session.Items().Find("planches")) == 7);
			// In the glass, one burns; not with what protects from it.
			const glm::ivec3 feet = BlockAt(session.GetPlayer().GetBody().Position);
			const auto bathe = [&]
			{
				for (int y = 0; y < 3; ++y) for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) session.GetWorld().SetBlock(feet + glm::ivec3(x, y, z), session.Blocks().Find("verre_fondu"));
				session.GetPlayer().GetBody().Position = glm::vec3(feet) + glm::vec3(0.5f, 0.1f, 0.5f);
				session.GetPlayer().Health().Wake();
				for (int i = 0; i < 70; ++i) session.Update({}, 1.0f / 60.0f);
				return session.GetPlayer().Health().Vigour();
			};
			session.GetPlayer().Flying = false;
			const float bare = bathe();
			session.GetPlayer().Drunk.Drink(*dynamic_cast<const Brew*>(session.Items().Find("breuvage_four")), 120.0f);
			const float safe = bathe();
			std::printf("in molten glass: %.0f left, %.0f with the potion\n", bare, safe);
			CHECK(bare < 85.0f && safe > 95.0f);
		}
		std::filesystem::remove_all(folder);
	}

	void TestWays()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_ways";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Ways";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		glm::ivec3 stones[2];
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			Player& player = session.GetPlayer();
			const auto use = [&](const glm::ivec3& at) { player.Open(Station::Way, at); session.Update({}, 1.0f / 60.0f); player.TakeOpened(); };
			const auto put = [&](const glm::ivec3& at) { for (int up = 1; up <= 3; ++up) session.GetWorld().SetBlock(at + glm::ivec3(0, up, 0), kAir); session.GetWorld().SetBlock(at, session.Blocks().Find("borne")); };
			stones[0] = BlockAt(player.GetBody().Position) + glm::ivec3(2, 1, 0);
			put(stones[0]);
			use(stones[0]);
			use(stones[0]);
			CHECK(session.Ways().size() == 1);
			session.Travel(0, player.GetBody().Position + glm::vec3(300.0f, 0.0f, 0.0f), true);
			wait(session);
			stones[1] = BlockAt(player.GetBody().Position) + glm::ivec3(3, 1, 0);
			put(stones[1]);
			use(stones[1]);
			CHECK(session.Ways().size() == 2 && session.Ways().begin()->second != std::next(session.Ways().begin())->second);
			CHECK(!session.TakeWay(stones[1] + glm::ivec3(0, 1, 0)));            // no stone there
			player.Health().Restore(100.0f, 10.0f);
			CHECK(!session.TakeWay(stones[0]));                                 // too cold
			player.Health().Restore(100.0f, 100.0f);
			CHECK(session.TakeWay(stones[0]) && player.Health().Warmth() < 90.0f);
			wait(session);
			CHECK(glm::length(player.GetBody().Position - (glm::vec3(stones[0]) + glm::vec3(0.5f, 1.0f, 0.5f))) < 0.6f);
			CHECK(session.GetWorld().BlockAt(stones[0]).Key() == "borne");
			session.NameWay(stones[0], "Home | base");
		}
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			CHECK(session.Ways().size() == 2 && session.Ways().at({ stones[0].x, stones[0].y, stones[0].z }) == "Home | base");
			session.GetWorld().Break(stones[0]);                               // gone, it is forgotten
			CHECK(session.Ways().size() == 1);
		}
		std::filesystem::remove_all(folder);
	}

	void TestGlideAndSkimmer(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.Glides = true;
		player.GetBody().Position = { 16.5f, 60.0f, 16.5f };
		PlayerIntent hold;
		hold.Jump = true;
		float fastest = 0.0f;
		for (int i = 0; i < 60 * 30 && !player.GetBody().OnGround(); ++i) { player.Update(world, hold, 1.0f / 60.0f); fastest = std::max(fastest, -player.GetBody().Velocity.y); }
		CHECK(player.GetBody().OnGround() && fastest < 8.0f && player.Health().Vigour() == 100.0f);

		TileSet tiles;
		Population sky(MakeBestiary(tiles), 5);
		sky.Appearing = false;
		Vitals prey;
		sky.Add(*sky.Find("voilier"), { 20.5f, 16.0f, 16.5f });
		for (int i = 0; i < 60 * 30; ++i) sky.Update(world, { 16.5f, 10.0f, 16.5f }, &prey, 0.35f, 1.0f / 60.0f);
		CHECK(sky.Count() == 1 && prey.Vigour() < 100.0f && prey.Vigour() > 20.0f);
		std::printf("a skimmer in 30 s takes %.0f\n", 100.0f - prey.Vigour());
	}

	// Lets what was asked for later happen.
	void Pass(World& world, float seconds) { for (int i = 0; i < int(seconds * 60.0f); ++i) world.Advance(1.0f / 60.0f); }

	void TestWater(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId water = f.Blocks.Find("eau"), rock = f.Blocks.Find("schiste");
		const auto count = [&] { int n = 0; for (int y = 0; y < 30; ++y) for (int z = -8; z < 32; ++z) for (int x = -8; x < 32; ++x) n += world.GetBlock({ x, y, z }) == water; return n; };
		world.SetBlock({ 12, 10, 12 }, f.Blocks.Find("clochelume"));
		world.SetBlock({ 10, 10, 10 }, water);
		Pass(world, 4.0f);
		CHECK(count() == 61);                                          // a diamond of five steps
		CHECK(world.GetMeta({ 13, 10, 10 }) == 3 && world.GetMeta({ 12, 10, 12 }) == 4);
		CHECK(world.Waking() == 0);                                    // and then it rests
		CHECK(FluidBlock::Current(world, { 12, 10, 10 }).x > 0.9f && FluidBlock::Current(world, { 10, 10, 10 }) == glm::vec3(0.0f));
		world.SetBlock({ 10, 10, 10 }, kAir);
		Pass(world, 6.0f);
		CHECK(count() == 0 && world.Waking() == 0);                    // without its spring it goes

		// From the top of a pillar: down, then at full strength again.
		for (int y = 10; y < 16; ++y) world.SetBlock({ 10, y, 10 }, rock);
		world.SetBlock({ 10, 16, 10 }, water);
		Pass(world, 6.0f);
		CHECK(world.GetMeta({ 11, 16, 10 }) == 1 && world.GetMeta({ 11, 12, 10 }) == FluidBlock::kFalling && world.GetMeta({ 16, 10, 10 }) == 5);
		CHECK(world.Waking() == 0);
		world.SetBlock({ 11, 14, 10 }, rock);                          // a fall cut short
		Pass(world, 6.0f);
		CHECK(world.GetBlock({ 11, 13, 10 }) != water || world.GetMeta({ 11, 13, 10 }) == FluidBlock::kFalling || world.GetMeta({ 11, 13, 10 }) > 0);
		world.SetBlock({ 10, 16, 10 }, kAir);
		Pass(world, 10.0f);
		CHECK(count() == 0 && world.Waking() == 0);

		// The jug.
		Player player;
		player.GetBody().Position = { 4.5f, 10.0f, 4.5f };
		player.Pitch = -1.0f;                                          // the ground ahead, -Z
		player.Bag().Add(*f.Items.Find("cruche_pleine"), 1);
		PlayerIntent use;
		use.Use = true;
		player.Update(world, use, 1.0f / 60.0f);
		CHECK(player.TakeGiven() == "cruche" && count() == 1 && player.Bag().Held().Empty());
		player.Update(world, {}, 1.0f / 60.0f);
		player.Bag().Add(*f.Items.Find("cruche"), 1);
		player.Update(world, use, 1.0f / 60.0f);
		CHECK(player.TakeGiven() == "cruche_pleine" && count() == 0);

		// The mesh of a slope: water lower and lower, never above its cell.
		const FluidBlock& fluid = static_cast<const FluidBlock&>(f.Blocks.Get(water));
		CHECK(fluid.Level(5) > 0.1f && fluid.Level(5) < fluid.Level(1) && fluid.Level(FluidBlock::kFalling) == 1.0f);
	}

	void TestHum(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const auto put = [&](int x, int y, int z, const char* key) { CHECK(world.SetBlock({ x, y, z }, f.Blocks.Find(key))); };
		const auto is = [&](int x, int y, int z, const char* key) { return world.BlockAt({ x, y, z }).Key() == key; };
		for (int x = 2; x < 20; ++x) put(x, 10, 5, "chantepierre");
		put(20, 10, 5, "lampe");
		put(20, 11, 5, "volet");
		put(1, 10, 5, "heurtoir");
		put(10, 11, 5, "muette");                                      // on the line: hums while the line does not
		put(10, 12, 5, "lampe");
		Pass(world, 1.0f);
		CHECK(is(20, 10, 5, "lampe") && is(20, 11, 5, "volet") && is(10, 12, 5, "lampe_vive"));
		const auto knock = [&] { world.BlockAt({ 1, 10, 5 }).OnUsed(world, { 1, 10, 5 }); Pass(world, 1.0f); };
		knock();
		CHECK(is(20, 10, 5, "lampe_vive") && is(20, 11, 5, "volet_ouvert") && is(10, 12, 5, "lampe") && world.GetMeta({ 7, 10, 5 }) == 1);
		CHECK(!world.TraitsAt({ 20, 11, 5 }).Solid && world.Waking() == 0);
		world.Occupied = [](const glm::ivec3& at) { return at == glm::ivec3(20, 11, 5); };
		knock();
		CHECK(is(20, 11, 5, "volet_ouvert") && is(20, 10, 5, "lampe"));   // not on someone
		world.Occupied = nullptr;
		Pass(world, 1.5f);
		CHECK(is(20, 11, 5, "volet"));
		knock();
		world.Break({ 12, 10, 5 });                                    // cut
		Pass(world, 1.0f);
		CHECK(is(20, 10, 5, "lampe") && world.GetMeta({ 11, 10, 5 }) == 1 && world.GetMeta({ 13, 10, 5 }) == 0);

		put(4, 10, 20, "dalle_sensible");
		put(5, 10, 20, "lampe");
		world.BlockAt({ 4, 10, 20 }).OnTouched(world, { 4, 10, 20 });
		Pass(world, 0.3f);
		CHECK(is(5, 10, 20, "lampe_vive"));
		Pass(world, 1.5f);
		CHECK(is(5, 10, 20, "lampe") && world.Waking() == 0);

		// A hush stone that hears itself beats for ever, without weighing more and more.
		put(10, 10, 25, "chantepierre"); put(11, 10, 25, "chantepierre"); put(11, 11, 25, "chantepierre"); put(10, 11, 25, "muette");
		int beats = 0;
		std::uint8_t last = 0;
		for (int i = 0; i < 600; ++i) { world.Advance(1.0f / 60.0f); const std::uint8_t now = world.GetMeta({ 10, 11, 25 }); beats += now != last; last = now; }
		CHECK(beats > 10 && beats < 60 && world.Waking() < 10);

		// By hand, through the player.
		Player player;
		player.GetBody().Position = { 1.5f, 10.0f, 7.5f };
		player.Pitch = -0.62f;
		PlayerIntent use;
		use.Use = true;
		const std::uint8_t before = world.GetMeta({ 1, 10, 5 });
		player.Update(world, use, 1.0f / 60.0f);
		player.Update(world, use, 1.0f / 60.0f);                       // held: only once
		CHECK(world.GetMeta({ 1, 10, 5 }) != before);
	}

	void TestLongFold(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 11);
		population.Appearing = false;
		population.Realm = 1;
		Drop left;
		population.OnFell = [&](const Drop& drop) { left = drop; };
		Vitals prey;
		const CreatureKind& kind = *population.Find("long_pli");
		CHECK(kind.Bell == "cloche_haute" && population.Find("morterrain")->Bell == "cloche");
		Creature& boss = population.Add(kind, { 16.5f, 14.0f, 24.5f });
		const glm::vec3 stand(16.5f, 10.0f, 16.5f);
		bool fell = false;
		float most = 0.0f, least = 1.0f, harm = 0.0f, seconds = 0.0f;
		for (int i = 0; i < 60 * 240 && !fell; ++i)                    // struck within reach only
		{
			population.Update(world, stand, &prey, 0.35f, 1.0f / 60.0f);
			harm += Vitals::kFull - prey.Vigour();
			prey.Restore(Vitals::kFull, Vitals::kFull);
			seconds += 1.0f / 60.0f;
			if (i % 30 || glm::length(boss.GetBody().Position - stand) > 4.5f) continue;
			const float before = boss.Greatness();
			fell = population.Strike(boss, 9.0f, stand);
			if (!fell) { most = std::max(most, before - boss.Greatness()); least = std::min(least, before - boss.Greatness()); }
		}
		std::printf("the Long Fold falls in %.0f s and takes %.0f\n", seconds, harm);
		CHECK(fell && left.Item == "soie_pli" && left.Count >= 6);
		CHECK(most > least * 3.0f && harm > 30.0f && harm < 900.0f);
		CHECK(population.CountOf(*population.Find("voilier")) == 2);

		// The needle: through a wall, never into it.
		for (int y = 10; y < 14; ++y) for (int x = 0; x < 32; ++x) for (int z = 10; z < 13; ++z) world.SetBlock({ x, y, z }, f.Blocks.Find("schiste"));
		Player player;
		player.GetBody().Position = stand;
		player.Bag().Add(*f.Items.Find("aiguille"), 1);
		PlayerIntent use;
		use.Use = true;
		player.Update(world, use, 1.0f / 60.0f);
		CHECK(player.GetBody().Position.z < 10.0f && !player.GetBody().Overlaps(world, player.GetBody().Position));
		CHECK(player.Health().Warmth() == 92.0f && player.Bag().CountOf(*f.Items.Find("aiguille")) == 1);
	}

	void TestLayers(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const BlockId layer = f.Blocks.Find("couche_schiste");
		for (int step = 0; step < 4; ++step) for (int x = 0; x < 20; ++x) world.SetBlock({ x, 10, 12 - step }, layer, std::uint8_t(step));
		for (int x = 0; x < 20; ++x) for (int z = 2; z < 9; ++z) world.SetBlock({ x, 10, z }, f.Blocks.Find("schiste"));
		CHECK(world.TopOf({ 5, 10, 12 }) == 0.25f && world.TopOf({ 5, 10, 9 }) == 1.0f && world.TopOf({ 5, 10, 14 }) == 0.0f);

		// Walks up without a jump, and stands on each at its height.
		Player player;
		player.GetBody().Position = { 8.5f, 10.0f, 16.5f };
		PlayerIntent ahead;
		ahead.Walk = { 0, 1 };
		float jolt = 0.0f, eye = player.Eye().y;
		for (int i = 0; i < 120; ++i) { player.Update(world, ahead, 1.0f / 60.0f); jolt = std::max(jolt, std::abs(player.Eye().y - eye)); eye = player.Eye().y; }
		CHECK(player.GetBody().Position.z < 9.0f && std::abs(player.GetBody().Position.y - 11.0f) < 0.01f);
		CHECK(jolt < 0.12f);                                           // the eye does not jump
		player.GetBody().Position = { 8.5f, 13.0f, 11.5f };
		player.GetBody().Velocity = glm::vec3(0.0f);
		for (int i = 0; i < 90; ++i) player.Update(world, {}, 1.0f / 60.0f);
		CHECK(std::abs(player.GetBody().Position.y - 10.5f) < 0.01f && player.GetBody().OnGround());

		// Laid one on the other by hand, then taken all together.
		player.GetBody().Position = { 25.5f, 10.0f, 25.5f };
		player.Pitch = -1.0f;
		player.Bag().Add(*f.Items.Find("couche_schiste"), 6);
		PlayerIntent use;
		use.Use = true;
		for (int i = 0; i < 4; ++i) { player.Update(world, {}, 1.0f / 60.0f); player.Update(world, use, 1.0f / 60.0f); }
		CHECK(world.GetBlock({ 25, 10, 24 }) == layer && world.GetMeta({ 25, 10, 24 }) == 3 && player.Bag().CountOf(*f.Items.Find("couche_schiste")) == 2);
		Random dice(1);
		CHECK(f.Blocks.Get(layer).Leaves({ world, { 25, 10, 24 }, 3 }, dice)[0].Count == 4);
	}

	void TestRuins(const Fixture& f)
	{
		// Reliquaries are found in both worlds, each on a floor, with room above.
		const TerraceGenerator terraces(f.Blocks, 42);
		const FoldGenerator fold(f.Blocks, 42);
		const BlockId seal = f.Blocks.Find("reliquaire");
		int high = 0, deep = 0, up = 0, standing = 0;
		for (int realm = 0; realm < 2; ++realm)
			for (int z = -8; z < 8; ++z)
				for (int x = -8; x < 8; ++x)
				{
					const ColumnData column = realm ? fold.Generate({ x, z }) : terraces.Generate({ x, z });
					for (int y = 1; y < kWorldHeight - 1; ++y)
						for (int k = 0; k < kSectionSize * kSectionSize; ++k)
						{
							const auto at = [&](int h) { return column.Blocks[std::size_t(h >> kSectionBits)]->Ids[std::size_t(CellIndex(k % kSectionSize, h & kSectionMask, k / kSectionSize))]; };
							if (at(y) != seal) continue;
							(realm ? up : y < kSeaLevel - 6 ? deep : high) += 1;
							standing += f.Blocks.Traits(at(y - 1)).Solid && at(y + 1) == kAir;
						}
				}
		std::printf("reliquaries in 512 x 512 blocks: %d in towers, %d in wells, %d in the Upper Fold\n", high, deep, up);
		CHECK(high >= 2 && deep >= 2 && up >= 4 && high + deep + up < 120 && standing == high + deep + up);

		// The steps of a belfry lead to its platform.
		ColumnBuilder out({ 0, 0 });
		for (int z = 0; z < kSectionSize; ++z) for (int x = 0; x < kSectionSize; ++x) out.Set(x, 20, z, f.Blocks.Find("schiste"));
		Random dice(5);
		BrokenBelfry(f.Blocks).Place(out, { 16, 20, 16 }, dice);
		World world(f.Blocks);
		Column& tower = world.Add({ 0, 0 });
		tower.Data = out.Finish();
		tower.Generated = true;
		Player player;
		player.GetBody().Position = { 17.5f, 21.0f, 11.0f };
		const glm::vec2 way[] = { { 17.5f, 13.8f }, { 19.2f, 13.9f }, { 19.4f, 18.6f }, { 18.2f, 19.4f }, { 14.4f, 19.4f }, { 13.5f, 18.2f }, { 13.5f, 14.4f }, { 14.6f, 13.5f }, { 18.5f, 13.6f }, { 18.4f, 15.5f } };
		for (const glm::vec2& next : way)
			for (int i = 0; i < 240; ++i)
			{
				const glm::vec2 gap = next - glm::vec2(player.GetBody().Position.x, player.GetBody().Position.z);
				if (glm::length(gap) < 0.12f) break;
				player.Yaw = std::atan2(-gap.x, -gap.y);
				PlayerIntent walk;
				walk.Walk = { 0.0f, std::min(1.0f, glm::length(gap) * 2.0f) };
				player.Update(world, walk, 1.0f / 60.0f);
			}
		std::printf("belfry climbed to %.2f\n", player.GetBody().Position.y);
		CHECK(std::abs(player.GetBody().Position.y - 31.0f) < 0.05f);
	}

	void TestTrinkets(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const auto wear = [&](Player& player, std::initializer_list<const char*> keys)
		{
			std::size_t i = 0;
			for (const char* key : keys) player.Trinkets[i++] = { f.Items.Find(key), 1, 0 };
			player.Helped = Trinket::Sum(player.Trinkets);
		};
		// Used, one is put on; a fourth takes the place of the first.
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
			const char* keys[] = { "perle_rebond", "crampon", "ruban", "longue_main" };
			for (const char* key : keys) { CHECK(f.Items.Find(key) != nullptr); player.Bag().Add(*f.Items.Find(key), 1); }
			PlayerIntent use;
			use.Use = true;
			for (int slot = 0; slot < 4; ++slot) { player.Bag().Select(slot); player.Update(world, {}, 1.0f / 60.0f); player.Update(world, use, 1.0f / 60.0f); CHECK(!player.TakeTold().empty()); }
			CHECK(player.Trinkets[0].What == f.Items.Find("crampon") && player.Trinkets[2].What == f.Items.Find("longue_main"));
			CHECK(player.Bag().CountOf(*f.Items.Find("perle_rebond")) == 1 && player.Bag().CountOf(*f.Items.Find("crampon")) == 0);
			CHECK(Trinket::Sum(player.Trinkets).Climbs && Trinket::Sum(player.Trinkets).Reach == 2.0f && Trinket::Sum(player.Trinkets).Leaps == 0);
		}
		// A second jump goes higher; a third is not given.
		const auto highest = [&](bool bead)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
			if (bead) wear(player, { "perle_rebond" });
			float top = 0.0f;
			for (int i = 0; i < 200; ++i)
			{
				PlayerIntent jump;
				jump.Jump = i >= 5 && i % 18 < 9;
				if (i > 60) jump.Jump = false;
				player.Update(world, jump, 1.0f / 60.0f);
				top = std::max(top, player.GetBody().Position.y - 10.0f);
			}
			return top;
		};
		const float once = highest(false), twice = highest(true);
		CHECK(once > 1.1f && once < 1.6f && twice > once + 0.8f && twice < 3.0f);
		// Up a wall five high, then over it.
		for (int y = 10; y < 15; ++y) for (int x = 12; x < 21; ++x) world.SetBlock({ x, y, 12 }, f.Blocks.Find("schiste"));
		for (const bool crampon : { false, true })
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 14.5f };
			if (crampon) wear(player, { "crampon" });
			PlayerIntent climb;
			climb.Jump = true;
			climb.Walk = { 0, 1 };
			float top = 0.0f;
			for (int i = 0; i < 180; ++i) { player.Update(world, climb, 1.0f / 60.0f); top = std::max(top, player.GetBody().Position.y); }
			CHECK(crampon ? top > 15.0f && player.GetBody().Position.z < 12.0f : top < 12.0f);
		}
		// The ribbon goes further than a jump.
		const auto far = [&](bool ribbon)
		{
			Player player;
			player.GetBody().Position = { 16.5f, 10.0f, 26.5f };
			if (ribbon) wear(player, { "ruban" });
			for (int i = 0; i < 60; ++i) { PlayerIntent go; go.Walk = { 0, 1 }; go.Jump = i == 5; go.Dive = i > 15; player.Update(world, go, 1.0f / 60.0f); }
			return 26.5f - player.GetBody().Position.z;
		};
		CHECK(far(true) > far(false) + 1.5f);
		Vitals bare, helped;
		helped.Lungs = 0.67f;
		helped.Ballast = 0.8f;
		bare.Land(20.0f);
		helped.Land(20.0f);
		CHECK(bare.Vigour() < 60.0f && helped.Vigour() > 90.0f);
	}

	void TestWard(const Fixture& f)
	{
		// The Coursewarden: its front is a wall, its back is not.
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		int back = 0, front = 0;
		for (const bool behind : { false, true })
		{
			Creature& warden = population.Add(*population.Find("veilleur"), { 16.5f, 10.0f, 16.5f });
			warden.Yaw = 0.0f;   // towards +z
			int& blows = behind ? back : front;
			while (warden.Alive() && blows < 100) { warden.Strike(5.0f, { 16.5f, 10.0f, behind ? 14.0f : 19.0f }); ++blows; }
		}
		CHECK(back <= 4 && front >= 12);

		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_ward";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Ward";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			Population& creatures = session.Creatures();
			creatures.Appearing = false;
			Player& player = session.GetPlayer();
			const glm::ivec3 at = BlockAt(player.GetBody().Position);
			for (int y = -1; y < 9; ++y) for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x) session.GetWorld().SetBlock(at + glm::ivec3(x, y, z), y < 0 ? session.Blocks().Find("schiste") : kAir);
			const glm::ivec3 seal = at + glm::ivec3(0, 1, -3);
			session.GetWorld().SetBlock(seal, session.Blocks().Find("reliquaire"));
			player.Yaw = player.Pitch = 0.0f;
			for (int i = 0; i < 20; ++i) session.Update({}, 1.0f / 60.0f);
			PlayerIntent use;
			use.Use = true;
			session.Update(use, 1.0f / 60.0f);
			CHECK(creatures.Keepers() == 3 && player.LastOpened() == Station::Hand);
			session.Update({}, 1.0f / 60.0f);
			CHECK(session.GetWorld().GetBlock(seal) == session.Blocks().Find("reliquaire"));   // while they stand
			session.Update(use, 1.0f / 60.0f);
			CHECK(creatures.Keepers() == 3);                           // not a second time
			creatures.DismissKeepers();
			session.Update({}, 1.0f / 60.0f);
			CHECK(session.GetWorld().GetBlock(seal) == session.Blocks().Find("reliquaire_ouvert"));
			int before = 0, after = 0;
			const auto count = [&] { int sum = 0; for (int i = 0; i < Inventory::kSlots; ++i) sum += dynamic_cast<const Trinket*>(player.Bag().At(i).What) != nullptr; return sum; };
			before = count();
			session.GetWorld().Break(seal, false);
			after = count();
			CHECK(before == 0 && after == 1);
			player.Trinkets[0] = { session.Items().Find("lest_plume"), 1, 0 };
		}
		{
			GameSession session(renderer, options, folder.string());
			CHECK(session.GetPlayer().Trinkets[0].What == session.Items().Find("lest_plume") && session.GetPlayer().Trinkets[1].Empty());
		}
		std::filesystem::remove_all(folder);
		Random dice(4);
		const World empty(f.Blocks);
		for (int i = 0; i < 60; ++i)
		{
			const auto finds = f.Blocks.Get(f.Blocks.Find("reliquaire_ouvert")).Leaves({ empty, glm::ivec3(0) }, dice);
			if (finds.size() != 4 || !dynamic_cast<const Trinket*>(f.Items.Find(finds.back().Item))) CHECK(false);
		}
	}

	void TestAngling(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		for (int z = 4; z < 14; ++z) for (int x = 10; x < 22; ++x) for (int y = 7; y < 10; ++y) world.SetBlock({ x, y, z }, f.Blocks.Find("eau"));
		const glm::vec3 hand(16.5f, 11.5f, 17.5f), ahead = glm::normalize(glm::vec3(0.0f, -0.1f, -1.0f));
		Angling line(7);
		int caught = 0, early = 0;
		for (int turn = 0; turn < 6; ++turn)
		{
			line.Throw(hand, ahead);
			for (int i = 0; i < 60 * 16 && !line.Bites(); ++i) line.Update(world, hand, 1.0f / 60.0f);
			CHECK(line.Floats() && line.Bites());
			caught += !line.Pull({}).empty();
			CHECK(!line.IsOut());
			line.Throw(hand, ahead);                                   // too early: nothing
			for (int i = 0; i < 90; ++i) line.Update(world, hand, 1.0f / 60.0f);
			early += !line.Pull({}).empty();
		}
		CHECK(caught == 6 && early == 0);
		line.Throw(hand, -ahead);                                      // on dry ground, nothing ever bites
		bool bit = false;
		for (int i = 0; i < 60 * 30; ++i) { line.Update(world, hand, 1.0f / 60.0f); bit |= line.Bites(); }
		CHECK(line.IsOut() && !line.Floats() && !bit);
		line.Update(world, hand + glm::vec3(0.0f, 0.0f, -40.0f), 1.0f / 60.0f);
		CHECK(!line.IsOut());
		// Each place has its own, and all of them exist.
		Random dice(2);
		std::map<std::string, int> above, under, cold;
		for (int i = 0; i < 400; ++i) { ++above[Angling::Catch({ true, false, 0, 0 }, dice)]; ++under[Angling::Catch({ false, true, 0, 0 }, dice)]; ++cold[Angling::Catch({ false, false, -0.6f, 0 }, dice)]; }
		CHECK(above["voilefin"] > 200 && under["aveugline"] > 200 && cold["givrelle"] > 150 && above.count("aveugline") == 0);
		for (const auto* all : { &above, &under, &cold }) for (const auto& [key, count] : *all) if (count && !f.Items.Find(key)) CHECK(false);
	}

	void TestBrews(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		player.Bag().Add(*f.Items.Find("breuvage_foulee"), 2);
		player.Bag().Add(*f.Items.Find("breuvage_plume"), 1);
		PlayerIntent use;
		use.Use = true;
		const auto drink = [&](int slot) { player.Bag().Select(slot); for (int i = 0; i < 60; ++i) player.Update(world, {}, 1.0f / 60.0f); player.Update(world, use, 1.0f / 60.0f); };
		drink(0);
		CHECK(player.Drunk.All().size() == 1 && player.Drunk.Sum().Pace > 0.3f && !player.TakeTold().empty());
		player.Drunk.Update(50.0f);
		drink(0);                                                      // the same: its time again, not twice its worth
		CHECK(player.Drunk.All().size() == 1 && player.Drunk.All()[0].Left > 119.0f && player.Drunk.Sum().Pace < 0.4f);
		drink(1);
		CHECK(player.Drunk.Sum().Leaps == 1 && player.Drunk.Sum().Glides && player.Bag().IsEmpty());
		Draughts again;
		again.Load(player.Drunk.Save(), f.Items);
		CHECK(again.All().size() == 2 && again.Save() == player.Drunk.Save());
		player.Drunk.Update(100.0f);
		CHECK(player.Drunk.All().size() == 1);
		player.Drunk.Update(100.0f);
		CHECK(player.Drunk.All().empty() && player.Drunk.Sum().Pace == 0.0f);
	}

	void TestElites(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		const glm::vec3 at(16.5f, 10.0f, 16.5f), far(24.5f, 10.0f, 16.5f);
		int kinds = 0;
		for (const EliteTrait& trait : EliteTraits())
		{
			CHECK(dynamic_cast<const Trinket*>(f.Items.Find(trait.Relic)) != nullptr);
			Population population(MakeBestiary(tiles), 11);
			population.Appearing = false;
			std::vector<Drop> left;
			int fell = 0;
			population.OnFell = [&](const Drop& drop) { left.push_back(drop); };
			population.OnElite = [&](const EliteTrait& which, const CreatureKind&) { fell += which.Key == trait.Key; };
			for (const CreatureKind& kind : population.Kinds())
			{
				if (!kind.Hostile) continue;
				kinds += &trait == &EliteTraits().front();
				population.Clear();
				left.clear();
				fell = 0;
				int plain = 0, rare = 0;
				Creature* who = &population.Add(kind, at);
				while (!population.Strike(*who, 1.0f, far) && plain < 5000) ++plain;
				population.Clear();
				left.clear();
				who = &population.Add(kind, at);
				who->Crown(trait);
				CHECK(population.Elite(far, 18.0f) == who && !population.Elite(far, 2.0f) && who->Left() == 1.0f);
				while (!population.Strike(*who, 1.0f, far) && rare < 25000) ++rare;
				CHECK(float(rare) > 0.9f * trait.Vigour * float(plain) && rare < 25000 && fell == 1);
				CHECK(std::any_of(left.begin(), left.end(), [](const Drop& drop) { return drop.Item == "noyau_elite"; }));
				population.Update(world, far, nullptr, 0.0f, 1.0f / 60.0f);
				CHECK(int(population.Count()) == trait.Splits && !population.Elite(at, 50.0f));
			}
		}
		std::printf("elite kinds: %d\n", kinds);
		CHECK(kinds >= 4);
		Vitals prey;
		prey.Fierce = 2.0f;
		prey.Blow(at, 10.0f);
		CHECK(prey.Vigour() == 80.0f);

		// Left alone with one of each, the raging one hurts more, and a blow of the draining one heals it.
		const auto harm = [&](const EliteTrait* trait)
		{
			Population population(MakeBestiary(tiles), 11);
			population.Appearing = false;
			float sum = 0.0f;
			population.Shoots = [&](const glm::vec3&, const glm::vec3&, const Shot& shot) { sum = std::max(sum, shot.Harm); };
			for (const CreatureKind& kind : population.Kinds()) if (kind.Hostile && !kind.Swims && kind.Realm == 0) { Creature& who = population.Add(kind, at); if (trait) who.Crown(*trait); }
			Vitals someone;
			for (int i = 0; i < 60 * 12; ++i) { population.Update(world, far, &someone, 1.0f, 1.0f / 60.0f); someone.Restore(100.0f, 100.0f); }
			CHECK(someone.Fierce == 1.0f);
			return sum;
		};
		const float plain = harm(nullptr), raging = harm(&EliteTraits()[1]);
		std::printf("hardest shot: %.1f, of a raging one %.1f\n", plain, raging);
		CHECK(plain > 0.0f && std::abs(raging - 1.6f * plain) < 0.1f);
	}

	void TestArmour(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.Bag() = {};
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		const char* const keys[] = { "casque_verdine", "jambieres_verdine", "bottes_verdine", "bottes_pli" };
		for (const char* key : keys) player.Bag().Add(*f.Items.Find(key), 1);
		PlayerIntent use;
		use.Use = true;
		const auto wear = [&](int slot) { player.Bag().Select(slot); for (int i = 0; i < 60; ++i) player.Update(world, {}, 1.0f / 60.0f); player.Update(world, use, 1.0f / 60.0f); };
		wear(0);
		wear(1);
		CHECK(!Armour::Whole(player.Suit) && Armour::Sum(player.Suit).Dig < 0.07f);
		wear(2);
		const Boons whole = Armour::Sum(player.Suit);
		CHECK(Armour::Whole(player.Suit) && whole.Dig > 0.2f && whole.Warding > 0.2f && whole.Warding < 0.3f);
		const Armour::Suit again = Armour::Load(Armour::Save(player.Suit), f.Items);
		for (std::size_t i = 0; i < again.size(); ++i) CHECK(again[i].What == player.Suit[i].What && !again[i].Empty());
		wear(3);                                                       // other boots: no set any more, and the old ones come back
		CHECK(!Armour::Whole(player.Suit) && player.Bag().CountOf(*f.Items.Find("bottes_verdine")) == 1 && player.Bag().CountOf(*f.Items.Find("bottes_pli")) == 0);
		CHECK(Armour::Load("casque_ferrane marteau rien", f.Items)[0].What == f.Items.Find("casque_ferrane"));
		for (const char* matter : { "ferrane", "fourrure", "verdine", "creux", "ardent", "pli" }) for (const char* part : { "casque_", "jambieres_", "bottes_" })
		{
			const Item* piece = f.Items.Find(std::string(part) + matter);
			CHECK(dynamic_cast<const Armour*>(piece) != nullptr);
		}
	}

	void TestMeals(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Player player;
		player.Bag() = {};
		player.GetBody().Position = { 16.5f, 10.0f, 16.5f };
		player.Bag().Add(*f.Items.Find("tarte_baies"), 1);
		player.Bag().Add(*f.Items.Find("brochette"), 1);
		player.Bag().Add(*f.Items.Find("breuvage_foulee"), 1);
		player.Health().Hurt(60.0f);
		PlayerIntent use;
		use.Use = true;
		const auto eat = [&](int slot) { player.Bag().Select(slot); for (int i = 0; i < 60; ++i) player.Update(world, {}, 1.0f / 60.0f); player.Update(world, use, 1.0f / 60.0f); };
		const float before = player.Health().Vigour();
		eat(0);
		CHECK(player.Health().Vigour() > before + 30.0f && player.Drunk.Sum().Pace > 0.1f);
		eat(1);                                                        // one meal at a time
		CHECK(player.Drunk.All().size() == 1 && player.Drunk.Sum().Pace == 0.0f && player.Drunk.Sum().Force > 0.1f);
		eat(2);                                                        // a potion goes with it
		CHECK(player.Drunk.All().size() == 2);
		Draughts again;
		again.Load(player.Drunk.Save(), f.Items);
		CHECK(again.All().size() == 2);

		// Every crop grows wild somewhere, and gives its own seeds.
		const TerraceGenerator land(f.Blocks, 42);
		const char* const crops[] = { "racine", "courge", "piment", "baie" };
		int found[4] = {};
		BlockId ids[4];
		for (int k = 0; k < 4; ++k) ids[k] = f.Blocks.Find(std::string(crops[k]) + "_sauvage");
		for (int z = -40; z < 40; z += 4) for (int x = -40; x < 40; x += 4)
		{
			const ColumnData column = land.Generate({ x, z });
			for (const auto& section : column.Blocks) if (section) for (const BlockId id : section->Ids) for (int k = 0; k < 4; ++k) found[k] += id == ids[k];
		}
		std::printf("wild crops: %d %d %d %d\n", found[0], found[1], found[2], found[3]);
		Random dice(3);
		for (int k = 0; k < 4; ++k)
		{
			CHECK(found[k] > 0);
			const auto left = f.Blocks.Get(f.Blocks.Find(std::string(crops[k]) + "_sauvage")).Leaves({ world, glm::ivec3(0) }, dice);
			CHECK(left.size() == 2 && left[1].Item == crops[k] && f.Items.Find(left[0].Item));
		}
	}

	void TestUndersong(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		Drop left;
		population.OnFell = [&](const Drop& drop) { if (drop.Item == "voix_creuse") left = drop; };
		const CreatureKind& voice = *population.Find("choriste");
		const glm::vec3 stand(16.5f, 10.0f, 16.5f);
		Creature& boss = population.Add(*population.Find("sous_chant"), { 16.5f, 11.0f, 22.5f });
		population.Update(world, stand, nullptr, 0.0f, 1.0f / 60.0f);
		CHECK(population.CountOf(voice) == 3);
		boss.Strike(50.0f, stand);
		CHECK(boss.Greatness() == 1.0f);                               // its voices keep it
		// Standing still, the waves hurt.
		Vitals still;
		for (int i = 0; i < 60 * 9; ++i) population.Update(world, stand, &still, 0.0f, 1.0f / 60.0f);
		CHECK(still.Vigour() < 90.0f);
		population.StrikeAround(stand, 12.0f, 40.0f);
		for (int i = 0; i < 60; ++i) population.Update(world, stand, nullptr, 0.0f, 1.0f / 60.0f);
		CHECK(population.CountOf(voice) == 0 && boss.GetBody().Position.y < 10.1f);   // silent, it falls
		boss.Strike(50.0f, stand);
		CHECK(boss.Greatness() < 0.85f);
		for (int i = 0; i < 60 * 8; ++i) population.Update(world, stand, nullptr, 0.0f, 1.0f / 60.0f);
		CHECK(population.CountOf(voice) == 3 && boss.GetBody().Position.y > 11.0f);   // and sings again
		int blows = 0;
		bool fell = false;
		for (int i = 0; i < 60 * 180 && !fell; ++i)
		{
			population.Update(world, stand, nullptr, 0.0f, 1.0f / 60.0f);
			if (i % 30 == 0) { ++blows; fell = population.Strike(boss, 9.0f, stand); if (!fell) population.StrikeAround(stand, 12.0f, 3.0f); }
		}
		CHECK(fell && left.Count >= 5 && blows > 20);
		for (int i = 0; i < 3; ++i) population.Update(world, stand, nullptr, 0.0f, 1.0f / 60.0f);
		CHECK(population.Count() == 0);                                // its voices go with it
		CHECK(population.Find("sous_chant")->Highest < float(kSeaLevel));
	}

	void TestHamlets(const Fixture& f)
	{
		const TerraceGenerator land(f.Blocks, 42), again(f.Blocks, 42);
		int found = 0;
		glm::ivec3 middle(0);
		for (int z = -3; z < 3; ++z)
			for (int x = -3; x < 3; ++x)
			{
				const auto hamlet = land.HamletIn(x, z);
				CHECK(hamlet == again.HamletIn(x, z));
				if (!hamlet) continue;
				++found;
				middle = *hamlet;
				CHECK(hamlet->y > kSeaLevel && land.GroundHeight(hamlet->x, hamlet->z) == hamlet->y);
				glm::ivec2 square(0);
				CHECK(land.NearestHamlet(glm::vec3(*hamlet), &square) == hamlet && square == glm::ivec2(x, z));
			}
		std::printf("  hamlets: %d of 36 squares\n", found);
		CHECK(found >= 12);
		CHECK(!FoldGenerator(f.Blocks, 42).HamletIn(0, 0));
		// What is built, whichever column it falls in.
		std::map<std::pair<int, int>, ColumnData> columns;
		const auto at = [&](glm::ivec3 where)
		{
			const std::pair column{ where.x >> kSectionBits, where.z >> kSectionBits };
			if (!columns.contains(column)) columns.emplace(column, land.Generate({ column.first, column.second }));
			return columns.at(column).Blocks[std::size_t(where.y >> kSectionBits)]->Ids[std::size_t(CellIndex(where.x & kSectionMask, where.y & kSectionMask, where.z & kSectionMask))];
		};
		CHECK(at(middle + glm::ivec3(0, 1, 0)) == f.Blocks.Find("foyer") && at(middle + glm::ivec3(2, 1, 0)) == f.Blocks.Find("trempoir"));
		CHECK(at(middle + glm::ivec3(-2, 1, 0)) == f.Blocks.Find("borne"));
		int houses = 0;
		for (int house = 0; house < Hamlet::kHouses; ++house)
		{
			const auto foot = land.HouseOf(middle, house);
			if (!foot) continue;
			++houses;
			int presses = 0, doors = 0, glass = 0;
			for (int y = 1; y < 9; ++y)
				for (int z = -4; z <= 4; ++z)
					for (int x = -4; x <= 4; ++x)
					{
						const BlockId block = at(*foot + glm::ivec3(x, y, z));
						presses += block == f.Blocks.Find("presse");
						glass += block == f.Blocks.Find("vitrail");
						if (y == 1 && std::max(std::abs(x), std::abs(z)) == 3 && std::min(std::abs(x), std::abs(z)) == 0) doors += block == kAir;
					}
			CHECK(presses == 1 && doors == 1 && glass >= 6);
		}
		CHECK(houses >= 5);
	}

	void TestErrands(const Fixture& f)
	{
		TileSet tiles;
		const Population population(MakeBestiary(tiles), 9);
		Errands errands(7);
		errands.IsHamlet = [](glm::ivec2 square) { return square == glm::ivec2(1, 0); };
		int kinds[4] = {}, unknown = 0;
		const auto check = [&](const Errand& errand)
		{
			++kinds[int(errand.What)];
			if (errand.What == Errand::Kind::Bring) unknown += !f.Items.Find(errand.Of);
			if (errand.What == Errand::Kind::Cull) unknown += !population.Find(errand.Of);
			if (errand.What == Errand::Kind::Carry) unknown += errand.To != glm::ivec2(1, 0);
			unknown += errand.Thanks.size() != 2 || errand.Count < 1;
			for (const Drop& thanks : errand.Thanks) unknown += !f.Items.Find(thanks.Item) || thanks.Count < 1;
		};
		Inventory bag;
		// Someone helped again and again, with whatever is asked.
		const Giver one{ 0, 0, 2 };
		for (int turn = 0; turn < 60; ++turn)
		{
			const Errand asked = errands.AskedBy(one);
			check(asked);
			CHECK(errands.Take(one) && !errands.Take(one) && !errands.Finish(one, bag, f.Items));
			if (asked.What == Errand::Kind::Bring) bag.Add(*f.Items.Find(asked.Of), asked.Count);
			for (int i = 0; i < asked.Count; ++i) { errands.Fell(asked.Of); errands.Opened(); }
			CHECK(!errands.Reach({ 5, 5 }));
			if (asked.What == Errand::Kind::Carry) CHECK(errands.Reach({ 1, 0 }) == one);
			CHECK(errands.Finish(one, bag, f.Items).has_value() && bag.IsEmpty() && !errands.Find(one));
		}
		CHECK(errands.Helped() == 60 && unknown == 0);
		CHECK(kinds[0] > 10 && kinds[1] > 5 && kinds[2] > 0 && kinds[3] > 3);
		// Three at most, and all of it is kept.
		for (int who = 0; who < 3; ++who) CHECK(errands.Take({ -2, 3, who }));
		CHECK(!errands.Take({ -2, 3, 4 }));
		Errands copy(7);
		copy.IsHamlet = errands.IsHamlet;
		copy.Load(errands.Save());
		CHECK(copy.Save() == errands.Save() && copy.All().size() == 3 && copy.Helped() == 60 && copy.AskedBy(one).Of == errands.AskedBy(one).Of);
		copy.Drop({ -2, 3, 1 });
		CHECK(copy.All().size() == 2 && copy.Take({ -2, 3, 4 }));
		copy.Load("");
		CHECK(copy.All().empty() && copy.Helped() == 0);
	}

	void TestTempering(const Fixture& f)
	{
		Inventory bag;
		const Item& tool = *f.Items.Find("serpe_verdine");
		bag.Add(tool, 1);
		bag.Add(*f.Items.Find("plaque_ferrane"), 40);
		CHECK(!Tempering::Do(bag, 0, f.Items));                        // no salt
		bag.Add(*f.Items.Find("sel_trempe"), 16);
		bag.WearOut(0);
		for (int i = 0; i < Tempering::kMost; ++i) CHECK(Tempering::Do(bag, 0, f.Items));
		CHECK(!Tempering::Do(bag, 0, f.Items) && !Tempering::Do(bag, 1, f.Items));
		CHECK(bag.At(0).Temper == 5 && bag.At(0).Wear == 0 && bag.At(0).Power() > 1.7f && bag.At(0).Lifetime() > 2 * tool.Lifetime());
		CHECK(bag.CountOf(*f.Items.Find("sel_trempe")) == 1 && bag.CountOf(*f.Items.Find("plaque_ferrane")) == 25);
		Inventory copy;
		copy.Load(bag.Save(), f.Items);
		CHECK(copy.At(0).Temper == 5 && copy.Save() == bag.Save());
		for (int i = 0; i < tool.Lifetime(); ++i) bag.WearOut(0);
		CHECK(!bag.At(0).Empty());                                     // it would have broken before
	}

	// Among them: they are home, they ask, and the thanks come.
	void TestTierfolk()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_hamlet";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Hamlet";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		{
			GameSession session(renderer, options, folder.string());
			const auto wait = [&] { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
			wait();
			session.Creatures().Appearing = false;
			std::optional<glm::ivec3> hamlet;
			glm::ivec2 square(0);
			for (int i = 0; i < 9 && !hamlet; ++i) hamlet = session.HamletIn(square = { i % 3 - 1, i / 3 - 1 });
			CHECK(hamlet.has_value());
			if (!hamlet) return;
			session.Travel(0, glm::vec3(*hamlet) + glm::vec3(0.5f, 1.2f, 2.5f), false);
			wait();
			const CreatureKind& kind = *session.Creatures().Find("tierfolk");
			for (int i = 0; i < 60 * 15 && session.Creatures().CountOf(kind) < 5; ++i) { session.Update({}, 1.0f / 60.0f); std::this_thread::sleep_for(std::chrono::milliseconds(1)); }
			const int home = session.Creatures().CountOf(kind);
			CHECK(home >= 5);
			for (int i = 0; i < 200; ++i) session.Update({}, 1.0f / 60.0f);
			CHECK(session.Creatures().CountOf(kind) == home);          // no more than one for each house
			// Face to face with one of them.
			Player& player = session.GetPlayer();
			Creature& near = session.Creatures().Add(kind, player.GetBody().Position + glm::vec3(0.0f, 0.0f, -1.8f));
			near.House = 0;
			near.Home = glm::vec3(*hamlet);
			player.Yaw = 0.0f;
			player.Pitch = -0.35f;
			PlayerIntent use;
			use.Use = true;
			session.Update(use, 1.0f / 60.0f);
			CHECK(player.TakeOpened() == Station::Errand && session.Talking() == (Giver{ square.x, square.y, 0 }));
			Errands& errands = session.Asked();
			CHECK(!session.FinishErrand() && errands.Take(session.Talking()));
			const Errand asked = errands.AskedBy(session.Talking());
			CHECK(!session.Describe(asked).empty());
			if (asked.What == Errand::Kind::Bring) player.Bag().Add(*session.Items().Find(asked.Of), asked.Count);
			for (int i = 0; i < asked.Count; ++i) { errands.Fell(asked.Of); errands.Opened(); }
			if (asked.What == Errand::Kind::Carry) errands.Reach(asked.To);
			CHECK(session.FinishErrand() && player.Bag().CountOf(*session.Items().Find("sel_trempe")) >= 1);
		}
		{
			GameSession session(renderer, options, folder.string());
			CHECK(session.Asked().Helped() == 1);
		}
		std::filesystem::remove_all(folder);
	}

	void TestFreight(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		Freight freight;
		std::map<std::array<int, 3>, Inventory> chests;
		freight.ChestAt = [&](const glm::ivec3& at) { return world.BlockAt(at).GetStation() == Station::Shelf ? &chests[{ at.x, at.y, at.z }] : nullptr; };
		int freed = 0;
		freight.OnFreed = [&](const ItemStack& stack) { freed += stack.Count; };
		world.OnPut = [&](const glm::ivec3& at, const Block& block) { freight.Notice(at, block); };
		const auto put = [&](int x, int y, int z, const char* key, int meta = 0) { CHECK(world.SetBlock({ x, y, z }, f.Blocks.Find(key), std::uint8_t(meta))); };
		const auto run = [&](float seconds) { for (int i = 0; i < int(seconds * 60.0f); ++i) { freight.Update(world, 1.0f / 60.0f); world.Advance(1.0f / 60.0f); } };
		const Item& ore = *f.Items.Find("eclat_ferrane");
		const Item& coal = *f.Items.Find("eclat_braisite");
		const Item& tool = *f.Items.Find("burin_ferrane");

		// A chest, a puller, a line with a corner, a step up and a step down, a chest.
		put(2, 10, 4, "rangement");
		put(3, 10, 4, "tireur", 0);
		for (int x = 4; x < 8; ++x) put(x, 10, 4, "convoyeur", 0);
		put(8, 10, 4, "convoyeur", 2);
		put(8, 11, 5, "convoyeur", 2);
		put(8, 10, 6, "convoyeur", 2);
		put(8, 10, 7, "rangement");
		Inventory& from = chests[{ 2, 10, 4 }];
		Inventory& to = chests[{ 8, 10, 7 }];
		from.Add(ore, 12);
		from.Put({ &tool, 1, 7, 2 });
		CHECK(freight.Machines() == 1);
		run(3.0f);
		CHECK(freight.Count() >= 3 && from.CountOf(ore) < 12);
		// Kept as it is, and it goes on from there.
		Freight copy;
		copy.Load(freight.Save(), f.Items);
		CHECK(copy.Count() == freight.Count() && copy.Machines() == 1 && copy.Save() == freight.Save());
		run(12.0f);
		CHECK(from.IsEmpty() && to.CountOf(ore) == 12 && freight.Count() == 0 && freed == 0);
		int worn = 0;
		for (int i = 0; i < Inventory::kSlots; ++i) worn += to.At(i).What == &tool && to.At(i).Wear == 7 && to.At(i).Temper == 2;
		CHECK(worn == 1);

		// A signal stops it; without a chest at the end, things wait in line and none is lost.
		put(4, 11, 4, "chantepierre");
		put(3, 11, 4, "chantepierre");
		put(4, 12, 4, "heurtoir", 1);
		run(0.5f);
		from.Add(ore, 20);
		run(3.0f);
		CHECK(from.CountOf(ore) == 20 && freight.Count() == 0);
		world.SetBlock({ 4, 12, 4 }, f.Blocks.Find("heurtoir"), 0);
		world.SetBlock({ 8, 10, 7 }, f.Blocks.Find("planches"));
		run(14.0f);
		CHECK(freight.Count() == 7 && from.CountOf(ore) == 13);
		CHECK(freight.TakeAt({ 8, 10, 6 }).What == &ore && freight.TakeAt({ 8, 10, 6 }).Empty());
		world.Break({ 5, 10, 4 });                                     // the belt goes, what was on it does not
		run(0.1f);
		CHECK(freed == 1);

		// Sorted: to the side that already has some, the others straight on.
		for (int x = 4; x < 8; ++x) put(x, 10, 20, x == 5 ? "trieur" : "convoyeur", 0);
		put(5, 10, 21, "rangement");
		put(8, 10, 20, "rangement");
		chests[{ 5, 10, 21 }].Add(coal, 1);
		for (int i = 0; i < 6; ++i) { const ItemStack one{ i % 2 ? &coal : &ore, 1, 0 }; CHECK(freight.Load(world, glm::ivec3(4, 10, 20), one)); CHECK(!freight.Load(world, glm::ivec3(4, 10, 20), one)); run(1.0f); }
		run(3.0f);
		const Inventory& side = chests[{ 5, 10, 21 }];
		const Inventory& last = chests[{ 8, 10, 20 }];
		CHECK(side.CountOf(coal) == 4 && last.CountOf(ore) == 3 && last.CountOf(coal) == 0);

		// Bodies: along the belt, and up the lift, to where it ends.
		Body body;
		body.Position = { 4.5f, 11.0f, 20.5f };
		const auto live = [&](float seconds, bool sinks) { float top = 0.0f; for (int i = 0; i < int(seconds * 60.0f); ++i) { body.Velocity.y -= 27.0f / 60.0f; body.Move(world, 1.0f / 60.0f); Freight::Carry(world, body, sinks, 1.0f / 60.0f); top = std::max(top, body.Position.y); } return top; };
		live(1.0f, false);
		CHECK(body.Position.x > 6.8f && body.Position.x < 7.9f);
		put(14, 9, 14, "ascenseur");
		body.Position = { 14.5f, 10.0f, 14.5f };
		body.Velocity = glm::vec3(0.0f);
		live(8.0f, false);
		CHECK(std::abs(body.Position.y - float(9 + LiftBlock::kHigh)) < 1.0f);
		live(8.0f, true);
		CHECK(body.Position.y < 10.6f);
		put(14, 20, 14, "planches");
		const float top = live(4.0f, false);
		CHECK(top > 17.5f && top < 18.6f);                             // a ceiling
		put(13, 9, 14, "chantepierre");
		put(13, 10, 14, "heurtoir", 1);
		live(0.1f, false);
		run(0.5f);
		live(4.0f, false);
		CHECK(std::abs(body.Position.y - 10.0f) < 0.1f);               // stopped by a signal
		// Put the way one looks.
		const Block& belt = f.Blocks.Get(f.Blocks.Find("convoyeur"));
		CHECK(belt.PlacedMeta(Face::Up, { 0.9f, -0.4f, 0.1f }) == 0 && belt.PlacedMeta(Face::Up, { 0.1f, -0.4f, -0.8f }) == 3);
		CHECK(belt.FaceTile(int(Face::Up), 2) != belt.FaceTile(int(Face::Up), 3) && belt.FaceTile(int(Face::East), 2) == belt.FaceTile(int(Face::North), 0));
	}

	// As many as there is enough for.
	void TestMakingMany(const Fixture& f)
	{
		const auto of = [&](const char* key) { const Recipe* out = nullptr; for (const Recipe& recipe : f.Recipes.All()) if (recipe.Result->Key() == key) { out = &recipe; break; } return out; };
		const Recipe &barrel = *of("tonneau"), &planks = *of("planches"), &wand = *of("baguette");
		const Item &wood = *f.Items.Find("planches"), &iron = *f.Items.Find("plaque_ferrane");
		Inventory bag;
		const auto times = [&](const Recipe& recipe) { return RecipeBook::Times(recipe, [&](const Item& item) { return bag.CountOf(item); }); };
		CHECK(times(barrel) == 0 && !RecipeBook::CanMake(barrel, bag));
		bag.Add(wood, 26);
		bag.Add(iron, 9);
		CHECK(times(barrel) == 3 && times(wand) == 0);                 // the planks lie twice in its pile: 8 for each
		int made = 0;
		while (RecipeBook::Make(barrel, bag)) ++made;
		CHECK(made == 3 && bag.CountOf(*barrel.Result) == 3 * barrel.Count && bag.CountOf(wood) == 2 && bag.CountOf(iron) == 6);
		bag.Add(*planks.Pile[0].What, 400);
		CHECK(times(planks) == wood.MaxStack() / planks.Count);        // a stack at most
		bag.Add(iron, 200);
		bag.Add(*f.Items.Find("hampe"), 200);
		CHECK(times(wand) == 1);                                       // it does not pile up
	}

	// The recipes kept in view.
	void TestReminders(const Fixture& f)
	{
		const RecipeBook& book = f.Recipes;
		const auto of = [&](const char* key, int number = 0) { const Recipe* out = nullptr; for (const Recipe& recipe : book.All()) if (recipe.Result->Key() == key && number-- == 0) { out = &recipe; break; } return out; };
		const Recipe *wand = of("baguette"), *great = of("grande_baguette"), *brush = of("pinceau"), *barrel = of("tonneau");
		CHECK(wand && great && brush && barrel);
		Reminders kept;
		kept.Toggle(*wand);
		kept.Toggle(*barrel);
		CHECK(kept.Holds(*wand) && kept.All().size() == 2);
		Reminders again;
		again.Load(kept.Save(book), book);
		CHECK(again.All() == kept.All());
		again.Load("-", book);
		CHECK(again.All().empty() && again.Save(book) == "-");
		again.Load("nothing 0;baguette 99;;baguette 0;baguette 0;", book);   // what is unknown is left out, nothing comes twice
		CHECK(again.All().size() == 1 && again.Holds(*wand));
		kept.Toggle(*great);
		kept.Toggle(*brush);                                              // the oldest makes room
		CHECK(kept.All().size() == Reminders::kMost && !kept.Holds(*wand) && kept.Holds(*brush));
		kept.Toggle(*brush);
		CHECK(!kept.Holds(*brush) && kept.All().size() == 2);

		// Planks lie twice in the pile of a barrel: they are said once.
		Inventory bag, chest;
		const Item& planks = *f.Items.Find("planches");
		bag.Add(planks, 3);
		chest.Add(planks, 2);
		const auto needs = Reminders::Needs(*barrel, { &bag, &chest });
		CHECK(needs.size() == 2 && needs[0].What == &planks && needs[0].Has == 5 && needs[0].Wants == 8 && !needs[0].Met());
		chest.Add(planks, 3);
		CHECK(Reminders::Needs(*barrel, { &bag, &chest })[0].Met() && !Reminders::Needs(*barrel, { &bag, &chest })[1].Met());
	}

	// The best thing of the bag for a block, or for a foe; what is in hand stays when nothing is better.
	void TestRightTool(const Fixture& f)
	{
		const auto block = [&](const char* key) -> const Block& { return f.Blocks.Get(f.Blocks.Find(key)); };
		Inventory bag;
		bag.Load("terreau:3;burin_bois:1;serpe_bois:1;-:0;-:0;-:0;-:0;-:0;racloir_bois:1;burin_ferrane:1:5;lame_ferrane:1;marteau_geode:1;", f.Items);
		const auto what = [&](int slot) { return slot < 0 ? std::string("none") : bag.At(slot).What->Key(); };
		CHECK(what(RightTool::For(bag, block("schiste"))) == "burin_ferrane");
		CHECK(what(RightTool::For(bag, block("terreau"))) == "racloir_bois");
		CHECK(what(RightTool::For(bag, block("lamellier"))) == "serpe_bois");
		CHECK(what(RightTool::For(bag, block("fondement"))) == "none");
		CHECK(what(RightTool::ForFoe(bag)) == "marteau_geode");   // it strikes harder than the iron sword
		// From the bag to a free place of the belt; nothing is lost.
		bag.Grasp(RightTool::For(bag, block("schiste")));
		CHECK(bag.Held().What->Key() == "burin_ferrane" && bag.Held().Wear == 5 && bag.At(0).Count == 3 && bag.At(1).What->Key() == "burin_bois");
		CHECK(RightTool::For(bag, block("schiste")) == bag.Selected());
		// Two as good: the one in hand.
		bag.Load("burin_bois:1:3;burin_bois:1:8;", f.Items);
		bag.Select(1);
		CHECK(RightTool::For(bag, block("schiste")) == 1);
		bag.Select(4);
		CHECK(RightTool::For(bag, block("schiste")) == 0);
		// What digs wide, only when nothing else does it. What the hand does as well: nothing.
		bag.Load("marteau_geode:1;terreau:4;", f.Items);
		CHECK(RightTool::For(bag, block("schiste")) == 0 && RightTool::For(bag, block("terreau")) == -1);
		bag.Load("burin_ferrane:1;lame_bois:1;lame_ferrane:1;", f.Items);
		CHECK(RightTool::ForFoe(bag) == 2);
		CHECK(RightTool::For(Inventory(), block("schiste")) == -1 && RightTool::ForFoe(Inventory()) == -1);
	}

	// Worn things are made good again, with one of what they are made of at a time, from the bag or the chests around.
	void TestRepairs(const Fixture& f)
	{
		RecipeBook book(f.Items);
		RegisterGameRecipes(book);
		const auto cost = [&](const char* key) { return Repairs::For(*f.Items.Find(key), book, f.Items); };
		const auto with = [&](const char* key) { return cost(key).What ? cost(key).What->Key() : std::string("none"); };
		CHECK(with("burin_ferrane") == "plaque_ferrane" && with("racloir_ferrane") == "plaque_ferrane" && with("burin_bois") == "planches");
		CHECK(with("bouclier_ferrane") == "plaque_ferrane" && with("lame_four") == "coeur_four" && with("fronde") == "feuillet" && with("ligne") == "eclat_ferrane");
		CHECK(cost("racloir_ferrane").Share == 1.0f && cost("burin_ferrane").Share > 0.3f && cost("burin_ferrane").Share < 0.5f);
		int made = 0;
		for (std::size_t i = 0; i < f.Items.Count(); ++i)   // each one can be, and never for more than what it is made of
		{
			const Item* item = &f.Items.Get(ItemId(i));
			if (item->Lifetime() == 0) continue;
			const Repairs::Cost one = Repairs::For(*item, book, f.Items);
			CHECK(one.What && one.What != item && one.Share > 0.0f && one.Share <= 1.0f);
			++made;
		}
		CHECK(made > 40);

		Inventory bag;
		bag.Load("terreau:3;burin_ferrane:1:200:2;lame_ferrane:1:10;burin_bois:1;plaque_ferrane:1;", f.Items);
		const std::vector<int> worn = Repairs::Worn(bag);
		CHECK(worn.size() == 2 && worn[0] == 1 && worn[1] == 2);
		const Repairs::Cost plate = cost("burin_ferrane");
		const int after = Repairs::After(bag.At(1), plate);
		CHECK(after > 0 && after < 200);
		CHECK(Repairs::Do(bag, 1, plate) && bag.At(1).Wear == after && bag.At(1).Temper == 2 && bag.CountOf(*plate.What) == 0);
		CHECK(!Repairs::Do(bag, 1, plate) && bag.At(1).Wear == after);   // nothing to pay with
		// From a chest, and no further than new.
		Inventory chest;
		chest.Add(*plate.What, 2);
		StorageNetwork around(std::vector<Inventory*>{ &chest });
		CHECK(Repairs::Do(bag, 2, cost("lame_ferrane"), &around) && bag.At(2).Wear == 0 && chest.CountOf(*plate.What) == 1);
		CHECK(!Repairs::Do(bag, 2, cost("lame_ferrane"), &around) && !Repairs::Do(bag, 0, plate, &around) && !Repairs::Do(bag, 3, plate, &around) && chest.CountOf(*plate.What) == 1);
	}

	// Fish come into a trap that stands in enough water, slower when others are near, and no more once it is full.
	void TestFishTrap(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const auto* trap = dynamic_cast<const FishTrapBlock*>(&f.Blocks.Get(f.Blocks.Find("nasse")));
		CHECK(trap && trap->GetStation() == Station::Shelf);
		const BlockId water = f.Blocks.Find("eau");
		for (int z = 2; z < 9; ++z) for (int x = 2; x < 14; ++x) CHECK(world.SetBlock({ x, 9, z }, water));
		const glm::ivec3 at(5, 9, 5), near(8, 9, 5), dry(5, 10, 12);
		CHECK(trap->CanBePut(world, at, 0) && !trap->CanBePut(world, dry, 0) && !trap->CanBePut(world, at + glm::ivec3(0, 1, 0), 0));

		Freight freight;
		std::map<std::array<int, 3>, Inventory> baskets;
		freight.ChestAt = [&](const glm::ivec3& there) { return world.BlockAt(there).GetStation() == Station::Shelf ? &baskets[{ there.x, there.y, there.z }] : nullptr; };
		freight.Known = [&](const std::string& key) { return f.Items.Find(key); };
		freight.CatchAt = [](const glm::ivec3&, Random& dice) { return std::string(Angling::Catch({}, dice)); };
		world.OnPut = [&](const glm::ivec3& there, const Block& block) { freight.Notice(there, block); };
		const auto held = [&](const glm::ivec3& there) { int count = 0; const Inventory& kept = baskets[{ there.x, there.y, there.z }]; for (int slot = 0; slot < kept.Slots(); ++slot) count += kept.At(slot).Count; return count; };
		const auto run = [&](int seconds) { for (int i = 0; i < seconds; ++i) freight.Update(world, 1.0f); };

		CHECK(world.SetBlock(at, trap->Id()) && freight.Machines() == 1 && FishTrapBlock::HasRoom(world, at));
		run(600);
		const int alone = held(at);
		CHECK(alone >= 3 && alone <= 16);                      // about one a minute
		const int rays = baskets.at(std::array<int, 3>{ 5, 9, 5 }).CountOf(*f.Items.Find("raie_schiste"));
		CHECK(rays > 0);
		run(6000);
		CHECK(held(at) == FishTrapBlock::kHolds);              // full
		CHECK(world.SetBlock(near, trap->Id()) && freight.Machines() == 2);
		baskets.clear();
		run(600);
		CHECK(held(at) + held(near) > 0 && held(at) + held(near) < 2 * FishTrapBlock::kHolds);
		Freight copy;
		copy.Load(freight.Save(), f.Items);
		CHECK(copy.Machines() == 2);
		// What is not water around it, or too little.
		for (int z = 3; z < 8; ++z) for (int x = 3; x < 7; ++x) if (x != 5 || z != 5) CHECK(world.SetBlock({ x, 9, z }, f.Blocks.Find("schiste")));
		baskets.clear();
		CHECK(!FishTrapBlock::HasRoom(world, at));
		run(1200);
		CHECK(held(at) == 0);
		world.Break(at);
		CHECK(world.GetBlock(at) == water && freight.Machines() == 1);   // the water is back
	}

	// What is thrown away can be taken back as it was, until something else is.
	void TestTrash(const Fixture& f)
	{
		const Item &dirt = *f.Items.Find("terreau"), &sword = *f.Items.Find("lame_ferrane");
		Trash trash;
		Inventory bag;
		CHECK(trash.Last().Empty() && !trash.Throw(bag, 0) && !trash.Throw(bag, -1) && !trash.TakeBack(bag));
		bag.Put({ &sword, 1, 7, 2 });
		bag.Add(dirt, 12);
		CHECK(trash.Throw(bag, 0) && bag.CountOf(sword) == 0 && bag.CountOf(dirt) == 12 && trash.Last().What == &sword);
		CHECK(!trash.Throw(bag, 0) && trash.Last().What == &sword);        // an empty slot changes nothing
		CHECK(trash.TakeBack(bag) && trash.Last().Empty() && bag.At(0).Wear == 7 && bag.At(0).Temper == 2);
		CHECK(trash.Throw(bag, 0) && trash.Throw(bag, 1) && trash.Last().What == &dirt && trash.Last().Count == 12 && bag.IsEmpty());
		bag.Add(dirt, dirt.MaxStack() * bag.Slots() - 5);
		CHECK(!trash.TakeBack(bag) && trash.Last().Count == 7);            // what does not fit stays there
	}

	// Where creatures can come is shown on the ground, by the same rules as theirs.
	void TestDangerMarks(const Fixture& f)
	{
		using Danger = Population::Danger;
		World world(f.Blocks);
		Flatland(world, f);
		for (int x = 6; x < 16; ++x) for (int z = 0; z < 16; ++z) for (int y = 10; y < 15; ++y)   // a closed room
			if (y == 14 || x == 6 || x == 15 || z == 0 || z == 15) world.SetBlock({ x, y, z }, f.Blocks.Find("schiste"));
		world.SetBlock({ 2, 10, 2 }, f.Blocks.Find("lampion"));
		ColumnNeighbourhood around;
		CHECK(world.Neighbourhood({ 0, 0 }, &Column::Generated, around));
		world.Find({ 0, 0 })->Data.Light = BuildLight(around, f.Blocks.TraitsTable());
		TileSet tiles;
		Population creatures(MakeBestiary(tiles), 9);
		CHECK(creatures.DangerAt(world, { 11, 10, 8 }, 0.0f) == Danger::Now);          // dark in the room, day or night
		CHECK(creatures.DangerAt(world, { 1, 10, 13 }, 0.0f) == Danger::Night && creatures.DangerAt(world, { 1, 10, 13 }, 1.0f) == Danger::Now);
		CHECK(creatures.DangerAt(world, { 11, 11, 8 }, 0.0f) == Danger::None && creatures.DangerAt(world, { 11, 9, 8 }, 0.0f) == Danger::None);   // in the air, in the rock
		CHECK(creatures.DangerAt(world, { 200, 10, 8 }, 1.0f) == Danger::None);        // not loaded

		// All those that come do so where it said they could.
		const glm::vec3 player(8.5f, 10.0f, 38.5f);
		int came = 0;
		for (int i = 0; i < 4000; ++i)
		{
			creatures.Clear();
			creatures.Update(world, player, nullptr, 1.0f, 0.31f);
			creatures.EachOne([&](Creature& who, const CreatureKind& kind) { if (kind.Hostile && !kind.Swims) { ++came; CHECK(creatures.DangerAt(world, BlockAt(who.GetBody().Position + glm::vec3(0.0f, 0.2f, 0.0f)), 1.0f) == Danger::Now); } });
		}
		CHECK(came > 5);

		// Near a Scarecrow, none comes; further, they still do.
		Scarecrows watch;
		watch.Notice({ 8, 10, 8 });
		CHECK(watch.Guards({ 8, 10, 8 }) && watch.Guards({ 8, 10, 32 }) && !watch.Guards({ 8, 10, 33 }) && !watch.Guards({ 26, 10, 26 }) && watch.Guards({ 8, -14, 8 }));
		Scarecrows again;
		again.Load(watch.Save());
		CHECK(again.Count() == 1 && again.Save() == watch.Save() && again.Guards({ 8, 10, 8 }));
		again.Forget({ 8, 10, 8 });
		CHECK(again.Count() == 0 && again.Save().empty() && !again.Guards({ 8, 10, 8 }));
		creatures.Guarded = [&](const glm::ivec3& at) { return watch.Guards(at); };
		CHECK(creatures.DangerAt(world, { 11, 10, 8 }, 0.0f) == Danger::None && creatures.DangerAt(world, { 1, 10, 13 }, 1.0f) == Danger::None);
		int hostile = 0, near = 0;
		for (int i = 0; i < 4000; ++i)
		{
			creatures.Clear();
			creatures.Update(world, player, nullptr, 1.0f, 0.31f);
			creatures.EachOne([&](Creature& who, const CreatureKind& kind) { if (!kind.Hostile) return; ++hostile; near += watch.Guards(BlockAt(who.GetBody().Position)); });
		}
		CHECK(near == 0);
		std::printf("with a scarecrow: %d hostile further\n", hostile);
		creatures.Guarded = nullptr;

		DangerMarks marks;
		marks.Update(world, creatures, { 8.5f, 10.0f, 8.5f }, 0.0f);
		CHECK(marks.All().empty() && !marks.Shown());
		marks.Show(true);
		for (int i = 0; i <= 2 * DangerMarks::kAround; ++i) marks.Update(world, creatures, { 8.5f, 10.0f, 8.5f }, 0.0f);
		CHECK(!marks.All().empty() && marks.All().size() <= DangerMarks::kMost);
		for (const DangerMarks::Mark& mark : marks.All()) CHECK(creatures.DangerAt(world, mark.At, 0.0f) == mark.What);
		std::vector<BodyPart> parts;
		marks.Build(0, parts);
		CHECK(parts.size() == marks.All().size());
		marks.Show(false);
		CHECK(marks.All().empty());
	}

	// A layer more on a wall or a floor, at once.
	void TestWand(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const auto* wand = dynamic_cast<const BuildingWand*>(f.Items.Find("baguette"));
		const auto* great = dynamic_cast<const BuildingWand*>(f.Items.Find("grande_baguette"));
		const Item& planks = *f.Items.Find("planches");
		const BlockId plank = f.Blocks.Find("planches");
		for (int x = 2; x < 6; ++x) for (int y = 14; y < 17; ++y) world.SetBlock({ x, y, 6 }, plank);   // a wall of 4 by 3
		world.SetBlock({ 2, 14, 5 }, f.Blocks.Find("schiste"));                                       // one of them is covered
		world.SetBlock({ 8, 14, 6 }, plank);                                                          // this one touches none
		const BlockHit wall{ .Hit = true, .Block = { 4, 15, 6 }, .Side = Face::North };
		const glm::vec3 low(4.2f, 30.0f, 1.0f), high(4.8f, 31.8f, 1.6f);
		Inventory bag;
		const auto plan = [&](const BuildingWand& with) { return with.Plan(world, wall, bag, low, high); };
		CHECK(wand && great && plan(*wand).empty());
		bag.Add(planks, 5);
		CHECK(plan(*wand).size() == 5 && plan(*wand)[0] == glm::ivec3(4, 15, 5));
		bag.Add(planks, 25);
		CHECK(plan(*wand).size() == 9 && plan(*great).size() == 11);
		for (const glm::ivec3& at : wand->Plan(world, { .Hit = true, .Block = { 10, 9, 10 }, .Side = Face::Up }, [&] { Inventory own; own.Add(*f.Items.Find(world.BlockAt({ 10, 9, 10 }).Key()), 40); return own; }(), low, high)) CHECK(at.y == 10 && std::abs(at.x - 10) <= 1 && std::abs(at.z - 10) <= 1);
		for (const glm::ivec3& at : plan(*great)) CHECK(at.z == 5 && world.BlockAt(at + glm::ivec3(0, 0, 1)).Id() == plank && world.TraitsAt(at).Replaceable);
		CHECK(great->Plan(world, wall, bag, { 4.2f, 14.0f, 5.2f }, { 4.8f, 15.8f, 5.8f }).size() == 9);   // not where one stands

		// Its frame: that of a single cell, then of two as one box, with no line between them.
		CHECK(BuildingWand::Frame({ { 1, 2, 3 } }, { 1, 2, 3 }).size() == 12);
		CHECK(BuildingWand::Frame({ { 1, 2, 3 }, { 2, 2, 3 } }, { 1, 2, 3 }).size() == 16);

		const auto use = [&](const BuildingWand& with, const BlockHit& at) { UseContext context{ world, at, low, high }; context.Bag = &bag; CHECK(!with.Use(context)); return context; };
		CHECK(use(*great, wall).Built && bag.CountOf(planks) == 19 && world.BlockAt({ 5, 16, 5 }).Id() == plank && world.BlockAt({ 2, 14, 5 }).Key() == "schiste" && !world.TraitsAt({ 7, 15, 5 }).Solid);
		// Nothing it cannot build with, and nothing taken from the bag then.
		CHECK(use(*wand, { .Hit = true, .Block = { 2, 14, 5 }, .Side = Face::Up }).Told.find("in your bag") != std::string::npos);
		world.SetBlock({ 10, 14, 6 }, f.Blocks.Find("rangement"));
		bag.Add(*f.Items.Find("rangement"), 3);
		CHECK(!use(*wand, { .Hit = true, .Block = { 10, 14, 6 }, .Side = Face::Up }).Built && bag.CountOf(*f.Items.Find("rangement")) == 3 && bag.CountOf(planks) == 19);
	}

	// A lot of one thing, by hand, by the cables, and across a save.
	void TestBarrels(const Fixture& f)
	{
		const Item& dirt = *f.Items.Find("terreau");
		const Item& ore = *f.Items.Find("eclat_ferrane");
		const Item& tool = *f.Items.Find("burin_ferrane");
		const int stack = dirt.MaxStack();
		Inventory barrel, bag;
		barrel.Dedicate(Barrels::kBulk);
		CHECK(barrel.OneKind() && barrel.Takes(dirt) && barrel.Takes(ore) && !barrel.Takes(tool) && !Barrels::Kind(barrel));

		bag.Add(dirt, 3 * stack);
		bag.Add(ore, 5);
		CHECK(Barrels::Use(barrel, bag, false).Moved && barrel.CountOf(dirt) == stack && bag.CountOf(dirt) == 2 * stack);
		CHECK(barrel.Takes(dirt) && !barrel.Takes(ore) && !barrel.Put({ &ore, 1 }) && Barrels::Kind(barrel) == &dirt);
		bag.Select(1);
		CHECK(Barrels::Use(barrel, bag, true).Moved && barrel.CountOf(dirt) == 3 * stack && bag.CountOf(dirt) == 0);
		CHECK(Barrels::Told(barrel) == "Holds " + std::to_string(3 * stack) + " " + dirt.Name());
		// Empty handed, or with something else: out, a stack or one.
		CHECK(Barrels::Use(barrel, bag, true).Moved && bag.CountOf(dirt) == 1);
		for (int slot = 0; slot < Inventory::kBelt; ++slot) if (bag.At(slot).Empty()) { bag.Select(slot); break; }
		CHECK(Barrels::Use(barrel, bag, false).Moved && bag.CountOf(dirt) == 1 + stack && barrel.CountOf(dirt) == 2 * stack - 1);
		// Into a full bag, nothing is lost.
		Inventory full;
		for (int slot = 0; slot < Inventory::kSlots; ++slot) full.Put({ &tool, 1 });
		CHECK(!Barrels::Use(barrel, full, false).Moved && barrel.CountOf(dirt) == 2 * stack - 1);

		// It holds far more than a chest, and no more than that.
		const int most = Inventory::kSlots * Barrels::kBulk * stack;
		Inventory large;
		large.Dedicate(Barrels::kBulk);
		CHECK(large.Add(dirt, most + 7) == 7 && large.CountOf(dirt) == most && !large.Put({ &dirt, 1 }));
		large.Dedicate(0);
		CHECK(large.OneKind());                       // not while it holds something
		Inventory again;
		again.Load(large.Save(), f.Items);
		CHECK(again.OneKind() && again.CountOf(dirt) == most && again.Save() == large.Save() && large.Save().size() < 40);
		again.Load(bag.Save(), f.Items);
		CHECK(!again.OneKind() && again.Save() == bag.Save());
		again.Load("=4;nothing_known:12", f.Items);
		CHECK(again.OneKind() && again.IsEmpty());
		CHECK(large.Take(dirt, most) == 0 && large.IsEmpty() && large.Takes(ore));

		// With cables: counted and drawn from as a chest is; an empty one is left to be chosen by hand.
		Inventory chest, empty;
		empty.Dedicate(Barrels::kBulk);
		StorageNetwork network({ &empty, &barrel, &chest });
		CHECK(network.Put({ &ore, 2 }) && chest.CountOf(ore) == 2 && empty.IsEmpty() && network.Slots() == Inventory::kSlots && network.Used() == 1);
		const int before = barrel.CountOf(dirt);
		CHECK(network.Put({ &dirt, 5 }) && barrel.CountOf(dirt) == before + 5 && chest.CountOf(dirt) == 0);
		Inventory out;
		CHECK(network.Withdraw({ &dirt, 1 }, stack, out) == stack && out.CountOf(dirt) == stack && barrel.CountOf(dirt) == before + 5 - stack);

		// Its front looks at who puts it, and shows what it holds to who stands before it.
		World world(f.Blocks);
		Flatland(world, f);
		const Block& block = f.Blocks.Get(f.Blocks.Find("tonneau"));
		const std::uint8_t meta = block.PlacedMeta(Face::Up, { 0.0f, 0.0f, 1.0f });
		CHECK(BarrelBlock::Front(meta) == glm::ivec3(0, 0, -1) && block.FaceTile(int(Face::North), meta) != block.FaceTile(int(Face::South), meta) && block.FaceTile(int(Face::East), meta) == block.FaceTile(int(Face::South), meta));
		CHECK(world.SetBlock({ 6, 10, 6 }, block.Id(), meta));
		Barrels::Stores stores;
		stores[{ 6, 10, 6 }] = barrel;
		const ItemModels models(const_cast<TileSet&>(f.Tiles));
		const auto shown = [&](const glm::vec3& eye) { std::vector<BodyPart> parts; Barrels::Build(world, stores, eye, models, parts); return parts; };
		const auto parts = shown({ 6.5f, 11.0f, 2.0f });
		CHECK(!parts.empty() && parts.size() <= Barrels::kPieces && shown({ 6.5f, 11.0f, 12.0f }).empty() && shown({ 6.5f, 11.0f, -40.0f }).empty());
		for (const BodyPart& part : parts) CHECK(std::abs(part.Center.z - 6.0f) < 0.1f);
		for (int x = 0; x < 14; ++x) if (x != 6) { world.SetBlock({ x, 10, 6 }, block.Id(), meta); Inventory& kept = stores[{ x, 10, 6 }]; kept.Dedicate(Barrels::kBulk); kept.Add(ore, 9); }
		CHECK(shown({ 6.5f, 11.0f, 2.0f }).size() <= Barrels::kPieces + stores.size());

		// Display Stands: never more boxes than their share, however many there are.
		Stands::Stores stands;
		for (int x = 0; x < 14; ++x) { world.SetBlock({ x, 10, 9 }, f.Blocks.Find("presentoir")); stands[{ x, 10, 9 }].Put({ f.Items.Find("lame_ferrane"), 1 }); }
		std::vector<BodyPart> several;
		Stands::Build(world, stands, { 6.5f, 11.0f, 2.0f }, 1.0f, models, several);
		CHECK(several.size() > stands.size() && several.size() <= Stands::kPieces + stands.size());
		several.clear();
		Stands::Build(world, stands, { 6.5f, 11.0f, -60.0f }, 1.0f, models, several);
		CHECK(several.empty());
	}

	// StratesTests --workshop=folder: a world called Workshop, with machines at work, to go and look at them.
	void TestNetwork(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		std::map<std::array<int, 3>, Inventory> chests;
		const auto chestAt = [&](const glm::ivec3& at) { return world.BlockAt(at).GetStation() == Station::Shelf ? &chests[{ at.x, at.y, at.z }] : nullptr; };
		const auto put = [&](int x, int y, int z, const char* key, int meta = 0) { CHECK(world.SetBlock({ x, y, z }, f.Blocks.Find(key), std::uint8_t(meta))); };
		const auto look = [&] { return StorageNetwork(world, glm::ivec3(2, 10, 4), chestAt); };
		const Item& ore = *f.Items.Find("eclat_ferrane");
		const Item& tool = *f.Items.Find("burin_ferrane");

		// terminal, cables, two chests, a crafting table; a third chest touches no cable.
		put(2, 10, 4, "terminal");
		for (int x = 3; x < 8; ++x) put(x, 10, 4, "fil");
		put(4, 10, 5, "rangement");
		put(6, 11, 4, "rangement");
		put(5, 10, 3, "presse");
		put(4, 10, 6, "rangement");
		CHECK(world.GetMeta(glm::ivec3(4, 10, 4)) == 0b010011);          // -X, +X and the chest at +Z
		Inventory& a = chests[{ 4, 10, 5 }];
		Inventory& b = chests[{ 6, 11, 4 }];
		Inventory& apart = chests[{ 4, 10, 6 }];
		a.Add(ore, 30);
		b.Add(ore, 45);
		apart.Add(ore, 9);
		b.Put({ &tool, 1, 7, 2 });

		// Without a core, nothing moves.
		Inventory bag;
		StorageNetwork network = look();
		CHECK(!network.HasCore() && network.Chests() == 2 && !network.Put({ &ore, 1 }) && network.Withdraw({ &ore, 1 }, 5, bag) == 0 && bag.IsEmpty());
		put(8, 10, 4, "noyau");
		network = look();
		CHECK(network.HasCore() && network.Chests() == 2 && network.CountOf(ore) == 75);
		CHECK(network.Stations().size() == 1 && network.Stations()[0] == Station::Press);

		// Listed once each, found by a piece of the name.
		CHECK(network.List().size() == 2);
		const auto found = network.List("PICK");
		CHECK(found.size() == 1 && found[0].What.What == &tool && found[0].What.Wear == 7 && found[0].What.Temper == 2);
		CHECK(network.List("nothing like it").empty());

		// Out: across chests, the tool as it was. In: next to its like.
		CHECK(network.Withdraw({ &ore, 1 }, 50, bag) == 50 && bag.CountOf(ore) == 50 && network.CountOf(ore) == 25);
		CHECK(network.Withdraw(found[0].What, 1, bag) == 1 && network.List("pick").empty());
		int slot = 0;
		while (bag.At(slot).What != &tool) ++slot;
		CHECK(bag.At(slot).Wear == 7 && bag.At(slot).Temper == 2);
		network.Store(bag, slot);
		CHECK(bag.CountOf(tool) == 0 && network.List("pick").size() == 1);
		CHECK(network.Put({ &ore, 1 }) && network.CountOf(ore) == 26 && apart.CountOf(ore) == 9);

		// Every recipe of what is linked: from the chests first, then the bag; all or nothing.
		const auto recipes = network.Recipes(f.Recipes);
		CHECK(std::any_of(recipes.begin(), recipes.end(), [](const Recipe* r) { return r->Where == Station::Press; }));
		CHECK(std::none_of(recipes.begin(), recipes.end(), [](const Recipe* r) { return r->Where == Station::Hearth || r->Where == Station::Trade; }));
		const Recipe* cable = nullptr;                                    // has the same layer twice
		for (const Recipe* r : recipes) if (r->Result->Key() == "fil") cable = r;
		CHECK(cable != nullptr);
		if (cable)
		{
			const Item& glass = *f.Items.Find("vitrail");
			const Item& plate = *f.Items.Find("plaque_ferrane");
			const Item& dust = *f.Items.Find("eclat_luminelle");
			a.Add(glass, 3); a.Add(plate, 1); b.Add(dust, 1);
			CHECK(!network.Make(*cable, bag) && network.CountOf(glass) == 3);
			bag.Add(glass, 2);
			CHECK(network.Make(*cable, bag));
			CHECK(network.CountOf(glass) == 0 && bag.CountOf(glass) == 1 && network.CountOf(plate) == 0 && network.CountOf(dust) == 0 && bag.CountOf(*cable->Result) == cable->Count);
		}

		// Full: refused, nothing lost.
		for (Inventory* chest : { &a, &b }) chest->Add(ore, 100000);
		const int full = network.CountOf(ore), held = bag.CountOf(ore);
		CHECK(!network.Put({ &ore, 1 }));
		for (int i = 0; i < Inventory::kSlots; ++i) network.Store(bag, i);
		CHECK(network.CountOf(ore) == full && bag.CountOf(ore) == held);

		// A cut cable leaves what is beyond it.
		world.Break({ 5, 10, 4 });
		network = look();
		CHECK(!network.HasCore() && network.Chests() == 1);
		CHECK(world.GetMeta(glm::ivec3(4, 10, 4)) == 0b010010);

		// Conveyors bring things to a core.
		Freight freight;
		freight.ChestAt = chestAt;
		freight.IsStore = [&](const glm::ivec3& at) { return world.BlockAt(at).Key() == "noyau"; };
		freight.Store = [&](const glm::ivec3& at, const ItemStack& stack) { return StorageNetwork(world, at, chestAt).Put(stack); };
		b = {};
		put(8, 10, 2, "convoyeur", 2); put(8, 10, 3, "convoyeur", 2);
		CHECK(freight.Load(world, glm::ivec3(8, 10, 2), { &ore, 1 }));
		for (int i = 0; i < 300; ++i) freight.Update(world, 1.0f / 60.0f);
		CHECK(freight.Count() == 0 && b.CountOf(ore) == 1);
	}

	void TestBuilding(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		std::vector<Drop> left;
		Random dice(3);
		world.OnBroken = [&](const BrokenBlock& broken, const Block& block) { for (const Drop& drop : block.Leaves(broken, dice)) left.push_back(drop); };
		const auto id = [&](const char* key) { return f.Blocks.Find(key); };
		const auto put = [&](int x, int y, int z, const char* key, int meta = 0) { CHECK(world.SetBlock({ x, y, z }, id(key), std::uint8_t(meta))); };
		Player player;
		const auto walk = [&](const glm::vec3& from, float yaw, float seconds, bool jump = false)
		{
			player.GetBody().Position = from;
			player.GetBody().Velocity = glm::vec3(0.0f);
			player.Yaw = yaw;
			PlayerIntent ahead;
			ahead.Walk = { 0, 1 };
			ahead.Jump = jump;
			for (int i = 0; i < int(seconds * 60.0f); ++i) { player.Update(world, ahead, 1.0f / 60.0f); world.Advance(1.0f / 60.0f); }
			return player.GetBody().Position;
		};
		constexpr float kEast = -1.5707963f;

		// Stairs are walked up; seen, stood on and aimed at where they are.
		put(10, 10, 8, "escalier_schiste", 0);
		put(11, 10, 8, "schiste"); put(12, 10, 8, "schiste");
		const glm::vec3 up = walk({ 8.5f, 10.0f, 8.5f }, kEast, 0.75f);
		CHECK(up.x > 10.8f && std::abs(up.y - 11.0f) < 0.02f);
		player.GetBody().Position = { 10.2f, 12.0f, 8.5f };
		player.GetBody().Velocity = glm::vec3(0.0f);
		player.GetBody().Width = 0.3f;
		for (int i = 0; i < 60; ++i) player.Update(world, {}, 1.0f / 60.0f);
		player.GetBody().Width = 0.6f;
		CHECK(std::abs(player.GetBody().Position.y - 10.5f) < 0.02f);
		const BlockHit low = CastBlockRay(world, { 10.25f, 13.0f, 8.5f }, { 0, -1, 0 }, 5.0f), high = CastBlockRay(world, { 10.75f, 13.0f, 8.5f }, { 0, -1, 0 }, 5.0f);
		CHECK(low.Hit && std::abs(low.Distance - 2.5f) < 0.001f && low.Side == Face::Up && high.Hit && std::abs(high.Distance - 2.0f) < 0.001f);
		const BlockHit riser = CastBlockRay(world, { 8.0f, 10.75f, 8.5f }, { 1, 0, 0 }, 5.0f);
		CHECK(riser.Hit && std::abs(riser.Distance - 2.5f) < 0.001f && riser.Side == Face::West);

		// A fence links to its like and to walls, and cannot be jumped over; one looks between its rails.
		for (int z = 0; z < 31; ++z) put(16, 10, z, "barriere");
		CHECK(world.GetMeta(glm::ivec3(16, 10, 12)) == 0b1100);
		put(17, 10, 12, "schiste");
		CHECK(world.GetMeta(glm::ivec3(16, 10, 12)) == 0b1101);
		const glm::vec3 stopped = walk({ 14.5f, 10.0f, 20.5f }, kEast, 2.0f, true);
		std::printf("jumping at a fence: stopped at %.3f %.3f\n", stopped.x, stopped.y);
		CHECK(stopped.x < 16.15f);                                     // its rails are at 16.4375, a body is 0.3 around
		CHECK(!CastBlockRay(world, { 14.0f, 10.6f, 20.2f }, { 1, 0, 0 }, 4.0f).Hit && CastBlockRay(world, { 14.0f, 10.4f, 20.2f }, { 1, 0, 0 }, 4.0f).Hit);
		// Its gate, shut and open.
		put(16, 10, 20, "portillon", 0);
		CHECK(walk({ 14.5f, 10.0f, 20.5f }, kEast, 1.0f).x < 16.3f);
		f.Blocks.Get(id("portillon")).OnUsed(world, { 16, 10, 20 });
		CHECK(walk({ 14.5f, 10.0f, 20.5f }, kEast, 1.0f).x > 17.5f);

		// Doors: two halves, one drop.
		for (int z = 0; z < 31; ++z) for (int y = 10; y < 13; ++y) put(24, y, z, "planches");
		world.SetBlock({ 24, 10, 6 }, kAir);
		world.SetBlock({ 24, 11, 6 }, kAir);
		const Block& door = f.Blocks.Get(id("porte"));
		CHECK(door.CanBePut(world, { 24, 10, 6 }, 0) && !door.CanBePut(world, { 24, 11, 6 }, 0));
		put(24, 10, 6, "porte", 0);
		CHECK(world.GetBlock({ 24, 11, 6 }) == door.Id());
		CHECK(walk({ 22.0f, 10.0f, 6.5f }, kEast, 1.0f).x < 24.0f);
		door.OnUsed(world, { 24, 11, 6 });
		CHECK((world.GetMeta({ 24, 10, 6 }) & 4) && (world.GetMeta({ 24, 11, 6 }) & 4));
		CHECK(walk({ 22.0f, 10.0f, 6.5f }, kEast, 1.0f).x > 25.5f);
		// Shut on someone, it lets go of them.
		player.GetBody().Position = { 24.3f, 10.0f, 6.5f };
		door.OnUsed(world, { 24, 10, 6 });
		CHECK(walk({ 24.3f, 10.0f, 6.5f }, kEast, 0.6f).x > 25.5f);
		// By a signal.
		put(23, 10, 5, "chantepierre"); put(23, 10, 6, "chantepierre"); put(23, 11, 5, "heurtoir", 1);
		for (int i = 0; i < 30; ++i) world.Advance(1.0f / 60.0f);
		CHECK((world.GetMeta({ 24, 10, 6 }) & 4) && (world.GetMeta({ 24, 11, 6 }) & 4));
		world.SetBlock({ 23, 11, 5 }, id("heurtoir"), 0);
		for (int i = 0; i < 30; ++i) world.Advance(1.0f / 60.0f);
		CHECK(!(world.GetMeta({ 24, 10, 6 }) & 4) && !(world.GetMeta({ 24, 11, 6 }) & 4));
		left.clear();
		world.Break({ 24, 11, 6 });
		CHECK(world.GetBlock({ 24, 10, 6 }) == kAir && left.size() == 1 && left[0].Item == "porte");

		// Beds, from either end.
		for (const int end : { 0, 1 })
		{
			left.clear();
			CHECK(f.Blocks.Get(id("lit")).CanBePut(world, { 4, 10, 24 }, 2));
			put(4, 10, 24, "lit", 2);
			CHECK(world.GetBlock({ 4, 10, 25 }) == id("lit") && world.BlockAt({ 4, 10, 25 }).GetStation() == Station::Rest);
			world.Break({ 4, 10, 24 + end });
			CHECK(world.GetBlock({ 4, 10, 24 }) == kAir && world.GetBlock({ 4, 10, 25 }) == kAir && left.size() == 1);
		}

		// A ladder up a wall, onto it, and it falls with the wall.
		for (int y = 10; y < 15; ++y) { put(6, y, 14, "planches"); put(7, y, 14, "planches"); put(5, y, 14, "echelle", 0); }
		const glm::vec3 top = walk({ 4.0f, 10.0f, 14.5f }, kEast, 2.6f);
		CHECK(top.y > 14.9f || top.x > 7.5f);
		CHECK(!f.Blocks.Get(id("echelle")).CanBePut(world, { 2, 10, 14 }, 0));
		left.clear();
		world.Break({ 6, 12, 14 });
		CHECK(world.GetBlock({ 5, 12, 14 }) == kAir && left.size() == 2);

		// A trapdoor holds who stands on it until it is opened.
		put(3, 11, 20, "trappe", 8);
		const auto stand = [&](const glm::vec3& at)
		{
			player.GetBody().Position = at;
			player.GetBody().Velocity = glm::vec3(0.0f);
			player.Yaw = 0.0f;
			for (int i = 0; i < 60; ++i) { player.Update(world, {}, 1.0f / 60.0f); world.Advance(1.0f / 60.0f); }
			return player.GetBody().Position.y;
		};
		CHECK(std::abs(stand({ 3.4f, 12.3f, 20.5f }) - 12.0f) < 0.02f);
		f.Blocks.Get(id("trappe")).OnUsed(world, { 3, 11, 20 });
		CHECK(std::abs(stand({ 3.4f, 12.3f, 20.5f }) - 10.0f) < 0.02f);

		// What hangs falls with what holds it, all the way down; curtains are drawn as one, and keep their colour.
		put(3, 15, 24, "planches");
		for (int y = 14; y > 11; --y) put(3, y, 24, "chaine");
		put(3, 11, 24, "lustre");
		CHECK(!f.Blocks.Get(id("lustre")).CanBePut(world, { 3, 11, 26 }, 0) && f.Blocks.Get(id("lustre")).Traits().LightEmitted > 0);
		left.clear();
		world.Break({ 3, 15, 24 });
		CHECK(world.GetBlock({ 3, 11, 24 }) == kAir && world.GetBlock({ 3, 13, 24 }) == kAir && left.size() == 5);
		put(3, 15, 26, "planches");
		for (int y = 14; y > 11; --y) put(3, y, 26, "rideau", 2 | 3 << 4);
		f.Blocks.Get(id("rideau")).OnUsed(world, { 3, 13, 26 });
		for (int y = 14; y > 11; --y) CHECK(world.GetMeta(glm::ivec3(3, y, 26)) == (2 | 4 | 3 << 4));
		f.Blocks.Get(id("rideau")).OnUsed(world, { 3, 12, 26 });
		CHECK(world.GetMeta(glm::ivec3(3, 14, 26)) == (2 | 3 << 4));

		// A shelf needs its wall; a pot stands on a table.
		put(3, 11, 28, "planches");
		CHECK(f.Blocks.Get(id("etagere")).PlacedMeta(Face::West, { 0.0f, 0.0f, 1.0f }) == 0 && f.Blocks.Get(id("etagere")).CanBePut(world, { 2, 11, 28 }, 0) && !f.Blocks.Get(id("etagere")).CanBePut(world, { 2, 11, 28 }, 1));
		put(5, 10, 28, "table");
		CHECK(f.Blocks.Get(id("pot_plumeau")).CanBePut(world, { 5, 11, 28 }, 0) && !f.Blocks.Get(id("pot_plumeau")).CanBePut(world, { 5, 13, 28 }, 0));

		// Every shaped block has a picture, and stays within its cell.
		for (std::size_t i = 0; i < f.Blocks.Count(); ++i)
		{
			const Block& block = f.Blocks.Get(BlockId(i));
			if (!block.Traits().Shaped) continue;
			int seen = 0;
			for (const Pixel& pixel : f.Items.Find(block.Key())->Picture(f.Tiles, 32)) seen += pixel.A > 127;
			CHECK(seen > 60);
			for (int meta = 0; meta < 16; ++meta)
			{
				BoxList boxes;
				block.Boxes(std::uint8_t(meta), boxes);
				bool within = boxes.begin() != boxes.end();
				for (const CellBox& box : boxes) within &= glm::all(glm::lessThan(box.Low, box.High)) && glm::all(glm::greaterThanEqual(box.Low, glm::vec3(0.0f))) && glm::all(glm::lessThanEqual(box.High, glm::vec3(1.0f)));
				CHECK(within);
				// Nor one through another: their faces would flicker.
				bool apart = true;
				for (const CellBox& a : boxes) for (const CellBox& b : boxes) if (&a < &b) apart &= !(glm::all(glm::lessThan(a.Low + 0.001f, b.High)) && glm::all(glm::greaterThan(a.High - 0.001f, b.Low)));
				if (!apart) std::printf("boxes through each other: %s %d\n", block.Key().c_str(), meta);
				CHECK(apart);
			}
		}
	}

	void TestAutomation(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		RecipeBook book(f.Items);
		RegisterGameRecipes(book);
		std::map<std::array<int, 3>, Inventory> chests;
		const auto hire = [&](Freight& freight)
		{
			freight.ChestAt = [&](const glm::ivec3& at) { return world.BlockAt(at).GetStation() == Station::Shelf ? &chests[{ at.x, at.y, at.z }] : nullptr; };
			freight.Known = [&](const std::string& key) { return f.Items.Find(key); };
			freight.Book = &book;
		};
		Freight freight;
		hire(freight);
		world.OnPut = [&](const glm::ivec3& at, const Block& block) { freight.Notice(at, block); };
		const auto put = [&](int x, int y, int z, const char* key, int meta = 0) { CHECK(world.SetBlock({ x, y, z }, f.Blocks.Find(key), std::uint8_t(meta))); };
		const auto run = [&](Freight& who, float seconds) { for (int i = 0; i < int(seconds * 60.0f); ++i) { who.Update(world, 1.0f / 60.0f); world.Advance(1.0f / 60.0f); } };
		const auto item = [&](const char* key) -> const Item& { return *f.Items.Find(key); };

		// Six ripe crops, one that is not, and one out of reach.
		put(8, 10, 8, "moissonneur");
		put(9, 10, 8, "rangement");
		for (int x = 5; x < 12; ++x) { put(x, 9, 6, "terreau"); put(x, 10, 6, "thermelle", x == 5 ? 1 : CropBlock::kRipe); }
		put(14, 9, 6, "terreau"); put(14, 10, 6, "thermelle", CropBlock::kRipe);
		run(freight, 10.0f);
		Inventory& grain = chests[{ 9, 10, 8 }];
		CHECK(grain.CountOf(item("epi_thermelle")) >= 12 && grain.CountOf(item("thermelle")) == 0);
		CHECK(world.GetMeta({ 8, 10, 6 }) == 0 && world.GetBlock({ 8, 10, 6 }) == f.Blocks.Find("thermelle"));   // sown again
		CHECK(world.GetMeta({ 5, 10, 6 }) == 1 && world.GetMeta({ 14, 10, 6 }) == CropBlock::kRipe);
		// With nowhere to put it, it waits.
		world.SetBlock({ 9, 10, 8 }, kAir);
		put(8, 10, 6, "thermelle", CropBlock::kRipe);
		run(freight, 3.0f);
		CHECK(world.GetMeta({ 8, 10, 6 }) == CropBlock::kRipe);

		// A crafter: from the chest behind to the one ahead.
		put(4, 10, 14, "rangement"); put(5, 10, 14, "fabricant", 0); put(6, 10, 14, "rangement");
		Inventory& from = chests[{ 4, 10, 14 }];
		Inventory& to = chests[{ 6, 10, 14 }];
		from.Add(item("lamellier"), 5);
		from.Add(item("eclat_braisite"), 3);
		from.Add(item("epi_thermelle"), 9);
		run(freight, 3.0f);
		CHECK(to.IsEmpty() && !freight.OrderAt({ 5, 10, 14 }));        // shown nothing
		CHECK(!freight.Order({ 5, 10, 14 }, item("lamellier")) && freight.Order({ 5, 10, 14 }, item("planches")));
		run(freight, 8.0f);
		CHECK(to.CountOf(item("planches")) == 15 && from.CountOf(item("lamellier")) == 0);
		// Bread wants a furnace beside it.
		CHECK(freight.Order({ 5, 10, 14 }, item("galette")));
		run(freight, 3.0f);
		CHECK(to.CountOf(item("galette")) == 0);
		put(5, 10, 15, "foyer");
		// What it was shown is saved.
		Freight again;
		hire(again);
		again.Load(freight.Save(), f.Items);
		CHECK(again.OrderAt({ 5, 10, 14 }) == &item("galette") && again.Machines() == freight.Machines());
		run(again, 6.0f);
		CHECK(to.CountOf(item("galette")) == 4 && from.CountOf(item("epi_thermelle")) == 1 && from.CountOf(item("eclat_braisite")) == 1);
		// A full chest ahead: nothing is lost.
		for (int slot = 0; slot < Inventory::kSlots; ++slot) to.Add(item("schiste"), item("schiste").MaxStack());
		to.Take(item("galette"), 4); to.Add(item("schiste"), item("schiste").MaxStack()); to.Take(item("planches"), 15); to.Add(item("schiste"), item("schiste").MaxStack());
		from.Add(item("epi_thermelle"), 3);
		run(again, 3.0f);
		CHECK(from.CountOf(item("epi_thermelle")) == 4 && from.CountOf(item("eclat_braisite")) == 1);
		// Gone, it forgets.
		world.SetBlock({ 5, 10, 14 }, kAir);
		CHECK(!freight.OrderAt({ 5, 10, 14 }));
	}

	void TestFarLife(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		TileSet tiles;
		Population population(MakeBestiary(tiles), 9);
		population.Appearing = false;
		const auto run = [&](const glm::vec3& player, Vitals* prey, float seconds) { for (int i = 0; i < int(seconds * 60.0f); ++i) population.Update(world, player, prey, 0.0f, 1.0f / 60.0f); };
		const std::string barrens = "Cinder Barrens", pans = "Salt Pans", heath = "Rime Heath";
		CHECK(population.Find("fournel")->Likes({ barrens, 0.0f, 0.0f, 1.0f }) && !population.Find("fournel")->Likes({ heath, 0.0f, 0.0f, 1.0f }) && population.Find("salin")->Likes({ pans, 1.0f, 0.0f, 1.0f }));
		// What each one leaves, craves and sheds exists.
		Random dice(5);
		for (const char* key : { "fournel", "glissegivre", "derivelle", "salin", "inextinguible" })
		{
			const auto who = population.Find(key)->Make();
			CHECK(f.Items.Find(who->Leaves(dice).Item) && (!*who->Craves() || f.Items.Find(who->Craves())) && (!*who->Sheds() || f.Items.Find(who->Sheds())));
		}
		const glm::vec3 stand(16.5f, 10.0f, 16.5f);

		// The Saltling lets one pass at a distance, then wakes.
		Creature& salt = population.Add(*population.Find("salin"), { 16.5f, 10.0f, 22.5f });
		Vitals calm;
		run(stand, &calm, 4.0f);
		CHECK(calm.Vigour() == 100.0f && std::abs(salt.GetBody().Position.z - 22.5f) < 0.01f);
		run({ 16.5f, 10.0f, 19.6f }, &calm, 4.0f);
		CHECK(calm.Vigour() < 95.0f);
		population.Clear();

		// The Sleetling hits who stands, misses who steps aside, and a wall stuns it.
		Creature* sleet = &population.Add(*population.Find("glissegivre"), { 16.5f, 10.0f, 24.5f });
		Vitals still;
		run(stand, &still, 8.0f);
		CHECK(still.Vigour() < 95.0f);
		population.Clear();

		// Under a Puffdrift, one is warm.
		population.Add(*population.Find("derivelle"), { 16.5f, 12.5f, 16.5f });
		Vitals cold;
		cold.Restore(50.0f, 20.0f);
		run(stand, &cold, 1.5f);
		CHECK(cold.Warmth() > 24.0f);
		population.Clear();

		// The Quenchless: away from its own fire, blows slide off; on a mark, it cracks.
		Drop left;
		population.OnFell = [&](const Drop& drop) { left = drop; };
		Creature& boss = population.Add(*population.Find("inextinguible"), { 16.5f, 10.0f, 27.5f });
		boss.Strike(100.0f, stand);
		CHECK(boss.Greatness() > 0.95f);
		Vitals slow;
		run(stand, &slow, 6.0f);
		CHECK(slow.Vigour() < 90.0f);                                  // whoever stays is burnt
		// Someone who leaves each mark in time, and strikes when it is cracked.
		Vitals quick;
		glm::vec3 at = stand;
		int blows = 0;
		bool fell = false;
		float turn = 0.0f, cracked = 0.0f, before = boss.Greatness();
		for (int i = 0; i < 60 * 300 && !fell; ++i)
		{
			// Around the middle of the field, always a little ahead of it.
			turn += 4.2f / 6.0f / 60.0f;
			at = glm::vec3(16.5f + 6.0f * std::sin(turn), 10.0f, 16.5f + 6.0f * std::cos(turn));
			population.Update(world, at, &quick, 0.0f, 1.0f / 60.0f);
			quick.Restore(std::max(quick.Vigour(), 1.0f), 100.0f);
			if (i % 20 == 0)
			{
				const float was = boss.Greatness();
				++blows;
				fell = population.Strike(boss, 12.0f, at);   // jade, at least, by then
				if (!fell && was - boss.Greatness() > 0.02f) cracked += 1.0f;
			}
		}
		std::printf("the Quenchless: %d blows, %d of them while cracked, from %.2f\n", blows, int(cracked), before);
		CHECK(fell && left.Item == "noyau_ardent" && left.Count >= 6 && cracked > 10.0f);
	}

	void TestVehicles(const Fixture& f)
	{
		World world(f.Blocks);
		Flatland(world, f);
		const auto put = [&](int x, int y, int z, const char* key, int meta = 0) { world.SetBlock(glm::ivec3(x, y, z), f.Blocks.Find(key), std::uint8_t(meta)); };
		Fleet fleet;
		const auto run = [&](const Steering& how, float seconds) { for (int i = 0; i < int(seconds * 60.0f); ++i) fleet.Update(world, how, 1.0f / 60.0f); };
		const Steering none;

		// ---- Rails join by themselves: round a bend, and one step up ----
		for (int x = 0; x <= 10; ++x) put(x, 10, 0, "rail");
		for (int z = 1; z <= 6; ++z) put(10, 10, z, "rail");
		put(10, 10, 7, "schiste"); put(10, 11, 7, "rail"); put(10, 10, 8, "schiste"); put(10, 11, 8, "rail");
		CHECK(world.GetMeta({ 5, 10, 0 }) == 3 && world.GetMeta({ 10, 10, 0 }) == 6 && world.GetMeta({ 0, 10, 0 }) == 1);
		CHECK(world.GetMeta({ 10, 10, 6 }) == (4 | 8 | 64) && world.GetMeta({ 10, 11, 7 }) == 12);
		CHECK(RailBlock::Next(world, { 10, 10, 6 }, 2) == glm::ivec3(10, 11, 7) && RailBlock::Next(world, { 10, 11, 7 }, 3) == glm::ivec3(10, 10, 6));

		// Pushed, it goes round the bend and up to the end; let go at the top, it stays.
		Vehicle* cart = fleet.Put("wagonnet", { 0.5f, 10.1f, 0.5f }, -1.5708f);
		run(none, 0.5f);
		CHECK(glm::length(cart->GetBody().Position - glm::vec3(0.5f, 10.1875f, 0.5f)) < 0.05f);
		fleet.Driven = cart;
		run({ { 0.0f, 1.0f }, { 1.0f, 0.0f, 0.0f } }, 2.6f);
		run({ { 0.0f, 1.0f }, { 0.0f, 0.0f, 1.0f } }, 4.0f);
		CHECK(glm::length(cart->GetBody().Position - glm::vec3(10.5f, 11.1875f, 8.5f)) < 0.05f);
		// And back down, the other way.
		run({ { 0.0f, 1.0f }, { 0.0f, 0.0f, -1.0f } }, 2.0f);
		run({ { 0.0f, 1.0f }, { -1.0f, 0.0f, 0.0f } }, 4.0f);
		CHECK(glm::length(cart->GetBody().Position - glm::vec3(0.5f, 10.1875f, 0.5f)) < 0.05f);
		// A Power Rail starts it alone; a signal holds it.
		fleet.Driven = nullptr;
		put(1, 10, 0, "rail_vif");
		cart->Nudge({ 1.5f, 0.0f, 0.0f });
		run(none, 5.0f);
		CHECK(cart->GetBody().Position.x > 9.0f);
		fleet.Remove(*cart);
		CHECK(fleet.Count() == 0);
		// Without its rail, it falls to the ground and stops.
		cart = fleet.Put("wagonnet", { 5.5f, 10.1f, 0.5f }, 0.0f);
		run(none, 0.2f);
		world.Break({ 5, 10, 0 });
		CHECK(world.GetMeta({ 4, 10, 0 }) == 2);
		run(none, 1.0f);
		CHECK(std::abs(cart->GetBody().Position.y - 10.0f) < 0.05f);
		fleet.Remove(*cart);

		// ---- The boat: floats, goes, turns, and stops on the bank ----
		for (int z = 14; z <= 30; ++z) for (int x = 2; x <= 30; ++x) { put(x, 9, z, "eau"); put(x, 8, z, "eau"); }
		Vehicle* boat = fleet.Put("bateau", { 6.5f, 9.75f, 22.5f }, -1.5708f);
		run(none, 2.0f);
		const float rest = boat->GetBody().Position.y;
		CHECK(rest > 9.5f && rest < 9.9f && std::abs(boat->GetBody().Position.x - 6.5f) < 0.1f);
		fleet.Driven = boat;
		run({ { 0.0f, 1.0f }, {} }, 3.0f);
		CHECK(boat->GetBody().Position.x > 14.0f && std::abs(boat->GetBody().Position.y - rest) < 0.05f);
		const float yaw = boat->Yaw;
		run({ { 1.0f, 0.0f }, {} }, 1.0f);
		CHECK(boat->Yaw < yaw - 0.8f);
		run({ { 0.0f, 1.0f }, {} }, 8.0f);
		CHECK(boat->GetBody().Position.x < 31.5f && boat->GetBody().Position.z < 31.5f && boat->GetBody().Position.z > 13.5f);
		Fleet again;
		again.Load(fleet.Save());
		CHECK(again.Count() == 1 && fleet.Save() == again.Save());
		CHECK(fleet.Aimed(boat->GetBody().Position + glm::vec3(0.0f, 3.0f, 0.0f), { 0.0f, -1.0f, 0.0f }, 4.0f) == nullptr);   // not the one it sits in
		fleet.Driven = nullptr;
		CHECK(fleet.Aimed(boat->GetBody().Position + glm::vec3(0.0f, 3.0f, 0.0f), { 0.0f, -1.0f, 0.0f }, 4.0f) == boat);
	}

	void TestGuide(const Fixture& f)
	{
		TileSet tiles;
		const std::vector<CreatureKind> kinds = MakeBestiary(tiles);
		std::unique_ptr<Guide> guide;
		const double time = Milliseconds([&] { guide = std::make_unique<Guide>(f.Blocks, f.Items, f.Recipes, kinds); });
		std::printf("the guide: written in %.1f ms\n", time);
		const auto page = [&](const char* key) -> const Guide::Page& { return guide->Of(*f.Items.Find(key)); };
		const auto tells = [&](const char* key, const char* text)
		{
			for (const Guide::Clue& clue : page(key).Found) if (clue.Text.find(text) != std::string::npos) return true;
			for (const std::string& note : page(key).Notes) if (note.find(text) != std::string::npos) return true;
			return false;
		};
		CHECK(tells("thermelle", "Break Tall Grass (about 1 in"));
		CHECK(tells("thermelle", "bare Dirt"));
		CHECK(page("thermelle").Found.back().Text.starts_with("Some Traders"));   // last: one cannot count on them
		CHECK(tells("epi_thermelle", "Plant Grain Seeds"));
		CHECK(tells("eclat_ferrane", "with at least the Stone Pickaxe"));
		CHECK(tells("eclat_verdine", "with at least the Iron Pickaxe"));
		CHECK(tells("cloche", "The Overburden"));
		CHECK(tells("coeur_strate", "Beat The Overburden"));
		CHECK(tells("clochelume", "Shalecoat"));
		// The first tool that does: of wood for what a hand takes too, better ones for the rest.
		const auto tool = [&](const char* block) { const Item* found = guide->ToolFor(f.Blocks.Get(f.Blocks.Find(block))); return found ? found->Key() : std::string(); };
		CHECK(tool("schiste") == "burin_bois");
		CHECK(tool("terreau") == "racloir_bois");
		CHECK(tool("tapis") == "racloir_bois");
		CHECK(tool("lamellier") == "serpe_bois");
		CHECK(tool("ferrane") == "burin_ocrelle");
		CHECK(tool("verdine") == "burin_ferrane");
		CHECK(tool("aurine") == "burin_verdine");
		CHECK(tool("lampion").empty());
		CHECK(tool("porte_scellee").empty());
		CHECK(guide->StationItem(Station::Press)->Key() == "presse" && guide->StationItem(Station::Hearth)->Key() == "foyer" && guide->StationItem(Station::Still)->Key() == "infusoir" && guide->StationItem(Station::Pot)->Key() == "marmite");
		CHECK(!guide->StationItem(Station::Hand));
		// Where things lie, as told, is where they are.
		for (int realm = 0; realm < 3; ++realm)
		{
			const Survey real = SurveyRealm(f, realm, 1, 12, 11);
			for (const char* key : { "braisite", "ferrane", "verdine", "luminelle", "aurine", "cobalt", "bleuargile", "racine_sauvage", "piment_sauvage", "baie_sauvage" })
			{
				const auto found = real.Found.find(f.Blocks.Find(key));
				if (found == real.Found.end() || found->second.Total < 60) continue;
				bool told = false;
				for (const Guide::Lie& lie : Guide::Lies(key))
				{
					if (lie.Realm != realm) continue;
					told = true;
					int within = 0, right = 0;
					for (int y = lie.Low; y <= lie.High; ++y) within += found->second.Heights[std::size_t(y)];
					for (const auto& [name, count] : found->second.Countries) if (!*lie.Countries || std::string(lie.Countries).find(name) != std::string::npos) right += count;
					CHECK(within * 10 >= found->second.Total * 9);
					CHECK(right * 10 >= found->second.Total * 8);
				}
				CHECK(told);
			}
		}
		CHECK(guide->WhereIs(*f.Items.Find("ferrane")).find("Home World, layers") == 0);
		CHECK(guide->WhereIs(*f.Items.Find("aurine")).find("Upper Fold") == 0);
		CHECK(guide->WhereIs(*f.Items.Find("baie_sauvage")).find("Rime Heath, Shiver Fields") != std::string::npos);
		CHECK(guide->WhereIs(*f.Items.Find("corail_or")).find("sea bed") != std::string::npos);
		bool pictured = false;
		for (const Guide::Clue& clue : page("eclat_ferrane").Found) pictured |= clue.Shown && clue.Shown->Key() == "ferrane" && clue.With && clue.With->Key() == "burin_ocrelle";
		CHECK(pictured);
		CHECK(page("presse").Made.size() == 1 && !page("planches").Used.empty());
		// Whatever one needs to make something, one is told how to get.
		for (const Recipe& recipe : f.Recipes.All())
			for (const Layer& layer : recipe.Pile) { const bool known = guide->Of(*layer.What).Known(); CHECK(known); if (!known) std::printf("    nobody says how to get %s\n", layer.What->Key().c_str()); }
		// The fish it speaks of are those that bite, and all of them.
		Random dice(3);
		for (int i = 0; i < 600; ++i)
		{
			Waters where;
			where.Above = i % 5 == 0;
			where.Under = i % 5 == 1;
			where.Night = i % 2 ? 1.0f : 0.0f;
			where.Heat = i % 3 == 0 ? -0.8f : i % 3 == 1 ? 0.8f : 0.0f;
			const char* fish = Angling::Catch(where, dice);
			CHECK(guide->Of(*f.Items.Find(fish)).Known());
		}
		std::string hidden;
		int count = 0;
		for (std::size_t id = 0; id < f.Items.Count(); ++id) if (const Item& item = f.Items.Get(ItemId(id)); !guide->Of(item).Known()) { hidden += item.Key() + " "; ++count; }
		std::printf("the guide: %d of %d things have no known way: %s\n", count, int(f.Items.Count()), hidden.c_str());
		CHECK(count < 40);
		CHECK(guide->Matching("grain se").size() == 1 && guide->Matching("GRAIN SE").size() == 1 && guide->Matching("zzz").empty());
	}

	void TestTips(const Fixture& f)
	{
		std::set<std::string> keys;
		for (const Tip& tip : Tips::All())
		{
			CHECK(keys.insert(tip.Key).second);
			CHECK(f.Items.Find(tip.Icon) != nullptr);
			CHECK(std::string(tip.Text).size() < 125);   // four lines on the card
		}
		std::map<std::string, int> bag;
		Situation now;
		now.Has = [&](const char* key) { return bag[key]; };
		const auto wait = [&](Tips& tips, float seconds) { for (float t = 0.0f; t < seconds; t += 0.5f) tips.Update(now, 0.5f); };
		Tips tips;
		wait(tips, 60.0f);
		CHECK(!tips.Current());                       // nothing to say
		bag["lamellier"] = 1;
		wait(tips, 1.0f);
		CHECK(tips.Current() && std::string(tips.Current()->Key) == "buches");
		now.Night = 0.6f;
		wait(tips, 5.0f);
		CHECK(std::string(tips.Current()->Key) == "buches");   // one at a time
		wait(tips, Tips::kShown);
		CHECK(!tips.Current());                       // then some quiet
		wait(tips, Tips::kQuiet);
		CHECK(tips.Current() && std::string(tips.Current()->Key) == "nuit");
		Tips again;
		again.Load(tips.Save());
		wait(again, 60.0f);
		CHECK(!again.Current());                      // told once, even after a rest
		now.Digging = &f.Blocks.Get(f.Blocks.Find("ferrane"));
		again.On = false;
		wait(again, 60.0f);
		CHECK(!again.Current());
		again.On = true;
		wait(again, 1.0f);
		CHECK(again.Current() && std::string(again.Current()->Key) == "trop_dur");
		Tips late;                                    // an old world: what one already has needs no telling
		wait(late, 60.0f);
		CHECK(!late.Current());
		// The wooden pickaxe: by hand, and it takes stone but no iron.
		const Item& wooden = *f.Items.Find("burin_bois");
		CHECK(wooden.BreakingSpeed(f.Blocks.Get(f.Blocks.Find("schiste"))) > 1.0f && !wooden.Harvests(*now.Digging));
	}

	void TestJournal(const Fixture& f)
	{
		Population bestiary(MakeBestiary(const_cast<TileSet&>(f.Tiles)), 1);
		std::set<std::string> keys;
		for (const Goal& goal : Journal::All())
		{
			CHECK(keys.insert(goal.Key).second && f.Items.Find(goal.Reward.Item) && goal.Count > 0);
			if (goal.What == Deed::Own) CHECK(f.Items.Find(goal.Of) != nullptr);
			if (goal.What == Deed::Fell) CHECK(goal.Of == "elite" || goal.Of == "raid" || bestiary.Find(goal.Of) != nullptr);
			if (goal.What == Deed::Open) CHECK(f.Blocks.Find(goal.Of) != kAir);
			if (goal.What == Deed::Ride && *goal.Of) CHECK(Vehicle::Make(goal.Of) != nullptr || bestiary.Find(goal.Of) != nullptr || f.Items.Find(goal.Of) != nullptr);
		}
		Journal journal;
		CHECK(journal.Next() == 0 && journal.Due() < 0);
		journal.Look([](const char* key) { return std::string(key) == "lamellier" ? 3 : 0; });
		CHECK(journal.Progress(0) == 3 && journal.Due() < 0);
		journal.Look([](const char* key) { return std::string(key) == "lamellier" ? 9 : 0; });
		CHECK(journal.Due() == 0);
		journal.Finish(0);
		journal.Note(Deed::Fell, "grisou");
		CHECK(journal.Due() < 0 && journal.Done() == 1 && journal.Next() == 1);
		journal.Note(Deed::Fell, "morterrain");
		CHECK(journal.Due() > 0 && Journal::All()[std::size_t(journal.Due())].Chapter == 4);
		Journal later;
		later.Load(journal.Save());
		CHECK(later.Done() == 1 && later.Due() == journal.Due() && later.Save() == journal.Save());
	}

	void TestLandmarks(const Fixture& f)
	{
		const TerraceGenerator now(f.Blocks, 42), before(f.Blocks, 42, 2);
		std::map<std::string, Site> found;
		int count = 0;
		for (int z = -8; z < 8; ++z)
			for (int x = -8; x < 8; ++x)
			{
				if (const auto old = before.SiteIn(x, z)) CHECK(glm::length(glm::vec2(float(old->Foot.x), float(old->Foot.z))) >= 900.0f);
				const auto site = now.SiteIn(x, z);
				if (!site) continue;
				++count;
				const glm::vec2 from(float(site->Foot.x), float(site->Foot.z));
				if (const auto known = found.find(site->What->Name()); known == found.end() || glm::length(from) < glm::length(glm::vec2(float(known->second.Foot.x), float(known->second.Foot.z)))) found[site->What->Name()] = *site;
			}
		std::printf("%d great ruins in 256 squares\n", count);
		CHECK(count > 90 && found.size() == 4);
		for (const auto& [name, site] : found)
		{
			std::printf("nearest %s: %d %d %d\n", name.c_str(), site.Foot.x, site.Foot.y, site.Foot.z);
			// All of it, put together from its columns.
			World world(f.Blocks);
			const glm::ivec2 reach = site.What->Reach(site.Seed);
			const ColumnPos low = ColumnPos::Of(site.Foot.x - reach.x, site.Foot.z - reach.y), high = ColumnPos::Of(site.Foot.x + reach.x, site.Foot.z + reach.y);
			for (int z = low.Z; z <= high.Z; ++z) for (int x = low.X; x <= high.X; ++x) { Column& column = world.Add({ x, z }); column.Data = now.Generate({ x, z }); column.Generated = true; }
			std::map<std::string, int> blocks;
			int loose = 0;
			for (int z = -reach.y; z <= reach.y; ++z)
				for (int x = -reach.x; x <= reach.x; ++x)
					for (int y = -20; y <= 20; ++y)
					{
						const glm::ivec3 at = site.Foot + glm::ivec3(x, y, z);
						const Block& block = world.BlockAt(at);
						++blocks[block.Key()];
						const bool matters = block.Key() == "rail" || block.Key() == "rail_vif" || block.Key() == "echelle" || block.Key() == "cache";
						if (matters && !block.CanStay(world, at)) { if (loose++ < 5) std::printf("  loose %s at %d %d %d\n", block.Key().c_str(), x, y, z); }
					}
			CHECK(loose == 0);
			CHECK(blocks["cache"] >= 1);
			if (name == "Viaduct")
			{
				CHECK(blocks["rail"] + blocks["rail_vif"] == 97 && blocks["cache"] == 2);
				// A cart put at one end reaches the other by itself.
				const glm::ivec3 along = reach.x > reach.y ? glm::ivec3(1, 0, 0) : glm::ivec3(0, 0, 1);
				Fleet fleet;
				const glm::vec3 from = glm::vec3(site.Foot - along * 48) + glm::vec3(0.5f, 1.1f, 0.5f), to = glm::vec3(site.Foot + along * 48) + glm::vec3(0.5f, 1.1f, 0.5f);
				Vehicle* cart = fleet.Put("wagonnet", from, along.x ? -1.5708f : 3.1416f);
				fleet.Update(world, {}, 1.0f / 60.0f);
				cart->Nudge(glm::vec3(along) * 3.0f);
				for (int i = 0; i < 60 * 20; ++i) fleet.Update(world, {}, 1.0f / 60.0f);
				CHECK(glm::length(cart->GetBody().Position - to) < 1.0f);
			}
			else CHECK(blocks["reliquaire"] == 1);
			if (name == "Old Quarry") CHECK(blocks["cache"] == 3 && blocks["escalier_appareil"] > 40);
			if (name == "Old Keep") CHECK(blocks["echelle"] >= 50);
		}
	}

	void TestCountries(const Fixture& f)
	{
		const TerraceGenerator now(f.Blocks, 42), before(f.Blocks, 42, 1);
		std::map<std::string, glm::ivec2> found, old, inside;
		bool near = false;
		for (int z = -3000; z <= 3000; z += 60)
			for (int x = -3000; x <= 3000; x += 60)
			{
				found.emplace(now.BiomeAt(x, z).Name, glm::ivec2(x, z));
				// Well inside, on dry ground.
				const std::string& here = now.BiomeAt(x, z).Name;
				if (!inside.contains(here) && now.GroundHeight(x, z) > kSeaLevel + 3 && now.BiomeAt(x - 60, z).Name == here && now.BiomeAt(x + 60, z).Name == here && now.BiomeAt(x, z - 60).Name == here && now.BiomeAt(x, z + 60).Name == here) inside.emplace(here, glm::ivec2(x, z));
				const std::string& name = before.BiomeAt(x, z).Name;
				old.emplace(name, glm::ivec2(x, z));
				const bool far = name == "Cinder Barrens" || name == "Shiver Fields" || name == "Parasol Wood" || name == "Salt Pans";
				near |= far && glm::length(glm::vec2(float(x), float(z))) < 730.0f;
				CHECK(!far || name == now.BiomeAt(x, z).Name);
			}
		CHECK(found.size() == 10 && old.size() == 10);
		CHECK(!near);                                                  // nothing moved where people live
		// What stands there does stand there.
		const std::pair<const char*, const char*> marks[] = { { "Cinder Barrens", "basalte" }, { "Shiver Fields", "glace" }, { "Parasol Wood", "ombelle" }, { "Salt Pans", "cristal_sel" } };
		for (const auto& [country, block] : marks)
		{
			CHECK(inside.contains(country));
			if (!inside.contains(country)) continue;
			std::printf("%s: first seen at ground %d\n", country, now.GroundHeight(found[country].x, found[country].y));
			const ColumnPos middle = ColumnPos::Of(inside[country].x, inside[country].y);
			int count = 0;
			for (int z = -2; z <= 2; ++z)
				for (int x = -2; x <= 2; ++x)
				{
					const ColumnData column = now.Generate({ middle.X + x, middle.Z + z });
					for (const auto& section : column.Blocks) count += int(std::count(section->Ids.begin(), section->Ids.end(), f.Blocks.Find(block)));
				}
			std::printf("%s around %d %d: %d of %s\n", country, inside[country].x, inside[country].y, count, block);
			CHECK(count > 20);
		}
	}

	void MakeWorkshop(const std::string& folder)
	{
		GameOptions options;
		options.World = "Workshop";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		GameSession session(renderer, options, folder);
		for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1));
		World& world = session.GetWorld();
		const glm::ivec3 base = BlockAt(session.GetPlayer().GetBody().Position) + glm::ivec3(-8, 0, -14);
		const auto put = [&](int x, int y, int z, const char* key, int meta = 0) { world.SetBlock(base + glm::ivec3(x, y, z), session.Blocks().Find(key), std::uint8_t(meta)); };
		for (int z = 0; z < 16; ++z) for (int x = 0; x < 17; ++x) for (int y = -4; y < 26; ++y) world.SetBlock(base + glm::ivec3(x, y, z), y < 0 ? session.Blocks().Find("appareil") : kAir);
		put(1, 0, 2, "rangement"); put(2, 0, 2, "tireur", 0);
		for (int x = 3; x < 14; ++x) put(x, 0, 2, x == 6 || x == 9 ? "trieur" : "convoyeur", 0);
		put(6, 0, 3, "rangement"); put(9, 0, 3, "rangement");
		put(14, 0, 2, "convoyeur", 2); put(14, 1, 3, "convoyeur", 2); put(14, 2, 4, "convoyeur", 2); put(14, 2, 5, "rangement");
		for (int y = 0; y < 2; ++y) { put(14, y, 5, "planches"); if (y < 1) put(14, y, 3, "planches"); put(14, y, 4, "planches"); }
		put(3, -1, 8, "ascenseur"); put(4, 8, 8, "planches"); put(5, 8, 8, "planches"); put(4, 8, 7, "planches"); put(5, 8, 7, "planches");
		for (int x = 7; x < 13; ++x) put(x, -1, 8, "convoyeur", 0);
		const auto chest = [&](int x, int y, int z) -> Inventory& { const glm::ivec3 at = base + glm::ivec3(x, y, z); return session.ShelfAt(at); };
		for (const char* key : { "eclat_ferrane", "eclat_braisite", "planches", "eclat_aurine", "clochelume" }) chest(1, 0, 2).Add(*session.Items().Find(key), 200);
		chest(6, 0, 3).Add(*session.Items().Find("eclat_braisite"), 1);
		chest(9, 0, 3).Add(*session.Items().Find("eclat_aurine"), 1);
		// A storage network: the terminal reaches the four chests, the crafting table and the furnace.
		put(4, 0, 11, "terminal"); for (int x = 5; x < 12; ++x) put(x, 0, 11, "fil"); put(12, 0, 11, "noyau");
		put(6, 0, 12, "rangement"); put(8, 0, 12, "rangement"); put(10, 0, 12, "rangement"); put(8, 1, 11, "fil"); put(8, 2, 11, "rangement");
		put(7, 0, 10, "presse"); put(9, 0, 10, "foyer");
		put(12, 0, 9, "convoyeur", 2); put(12, 0, 10, "convoyeur", 2);
		// A farm that bakes: crops, a harvester, a belt, a chest, a crafter by a furnace, a chest.
		{
			const auto at = [&](int x, int y, int z, const std::string& key, int meta = 0) { world.SetBlock(base + glm::ivec3(18 + x, y, z - 14), session.Blocks().Find(key), std::uint8_t(meta)); };
			for (int z = 0; z < 11; ++z) for (int x = 0; x < 15; ++x) for (int y = -4; y < 12; ++y) world.SetBlock(base + glm::ivec3(18 + x, y, z - 14), y < 0 ? session.Blocks().Find(y < -1 ? "terreau" : "appareil") : kAir);
			for (int z = 1; z < 10; ++z) for (int x = 0; x < 9; ++x) if ((z != 5 || x < 4) && !(x == 4 && z == 5)) { at(x, -1, z, "terreau"); at(x, 0, z, "thermelle", (x + z) % 4); }
			at(4, 0, 5, "moissonneur");
			for (int x = 5; x < 10; ++x) at(x, 0, 5, "convoyeur", 0);
			at(10, 0, 5, "rangement"); at(11, 0, 5, "fabricant", 0); at(12, 0, 5, "rangement"); at(11, 0, 6, "foyer");
			session.ShelfAt(base + glm::ivec3(28, 0, -9)).Add(*session.Items().Find("eclat_braisite"), 60);
			session.Goods().Order(base + glm::ivec3(29, 0, -9), *session.Items().Find("galette"));
		}
		// A small house and its garden: everything one builds with.
		{
			const auto at = [&](int x, int y, int z, const std::string& key, int meta = 0) { world.SetBlock(base + glm::ivec3(18 + x, y, z), session.Blocks().Find(key), std::uint8_t(meta)); };
			for (int z = -1; z < 16; ++z) for (int x = -1; x < 15; ++x) for (int y = -4; y < 14; ++y) world.SetBlock(base + glm::ivec3(18 + x, y, z), y < 0 ? session.Blocks().Find(y < -1 ? "terreau" : "tapis") : kAir);
			for (int z = 2; z <= 9; ++z) for (int x = 3; x <= 11; ++x)
			{
				at(x, -1, z, "planches");
				const bool wall = x == 3 || x == 11 || z == 2 || z == 9, corner = (x == 3 || x == 11) && (z == 2 || z == 9);
				for (int y = 0; y < 4; ++y) if (wall) at(x, y, z, corner ? "lamellier" : y == 0 ? "appareil" : "enduit_blanc");
			}
			for (int step = 0; step < 5; ++step)   // the roof
				for (int x = 2; x <= 12; ++x) { at(x, 4 + step, 1 + step, "escalier_rosepierre", 2); at(x, 4 + step, 10 - step, "escalier_rosepierre", 3); if (x == 3 || x == 11) for (int z = 2 + step; z <= 9 - step; ++z) at(x, 4 + step, z, "enduit_orange"); }
			at(7, 0, 9, "porte", 3);
			for (const int x : { 5, 9 }) for (int y = 1; y < 3; ++y) at(x, y, 9, "vitre");
			at(11, 1, 5, "verre_bleu"); at(11, 2, 5, "verre_violet"); at(11, 1, 6, "verre_rouge"); at(11, 2, 6, "verre_jaune");
			at(4, 0, 5, "lit", 3); at(4, 0, 7, "bibliotheque"); at(4, 1, 7, "bibliotheque");
			at(8, 0, 5, "table"); at(8, 1, 5, "bougie"); at(9, 0, 5, "chaise", 0); at(7, 0, 5, "chaise", 1);
			for (int y = 0; y < 4; ++y) at(10, y, 3, "echelle", 3);
			for (int x = 0; x < 14; ++x) { if (x != 7) at(x, 0, 14, "barriere"); at(x, 0, 0, "muret"); }
			for (int z = 1; z < 14; ++z) { at(0, 0, z, "barriere"); at(13, 0, z, "barriere"); }
			at(7, 0, 14, "portillon", 3);
			at(9, 0, 12, "panneau", 3);
			session.Write(base + glm::ivec3(27, 0, 12), "Welcome home");
			int k = 0;
			for (const PaintColor& color : kPaintColors) { at(1, k / 4, 2 + k % 4, std::string("enduit_") + color.Key); at(1, k / 4, 8 + k % 4, std::string("verre_") + color.Key); ++k; }
		}
		// Three painted houses: a village, with its Guard.
		{
			const auto at = [&](int x, int y, int z, const std::string& key, int meta = 0) { world.SetBlock(base + glm::ivec3(x - 30, y, z), session.Blocks().Find(key), std::uint8_t(meta)); };
			for (int z = -6; z < 16; ++z) for (int x = 0; x < 30; ++x) for (int y = -4; y < 16; ++y) at(x, y, z, y == -1 ? "tapis" : y < 0 ? "terreau" : "");
			const struct { const char* Wall; int Roof; const char* Works; } houses[3] = { { "enduit_rouge", 0, "ratelier" }, { "enduit_jaune", 6, "foyer" }, { "enduit_bleu", 3, "marmite" } };
			for (int house = 0; house < 3; ++house)
			{
				const int left = 2 + 9 * house;
				const auto& of = houses[house];
				for (int z = 0; z < 7; ++z) for (int x = 0; x < 7; ++x)
				{
					const bool wall = x == 0 || x == 6 || z == 0 || z == 6, post = (x == 0 || x == 6) && (z == 0 || z == 6);
					at(left + x, -1, 6 + z, "planches");
					if (wall) for (int y = 0; y < 3; ++y) at(left + x, y, 6 + z, post ? "lamellier" : y == 1 && (x == 1 || x == 5) ? "verre_blanc" : of.Wall);
					else at(left + x, 0, 6 + z, "carpette", ((x + z) % 2 ? of.Roof : 0) << 4);
				}
				for (int x = -1; x < 8; ++x) for (int z = -1; z < 8; ++z)
				{
					const int up = std::min({ z + 1, 7 - z, 4 });
					if (z < 4) at(left + x, 3 + up - 1 + (up == 0), 6 + z, "escalier_enduit", 2 | of.Roof << 4);
					if (z > 2 && z < 8) at(left + x, 3 + std::max(0, 7 - z) - 1 + (z == 7), 6 + z, "escalier_enduit", 3 | of.Roof << 4);
					if (x == 0 || x == 6) for (int y = 3; y < 2 + up; ++y) if (z > 0 && z < 6) at(left + x, y, 6 + z, of.Wall);
				}
				for (int x = 1; x < 6; ++x) for (int z = 1; z < 6; ++z) at(left + x, 3, 6 + z, "dalle_enduit", 4);
				for (int y = 0; y < 2; ++y) at(left + 3, y, 6, "porte", y ? 10 : 2);
				at(left + 5, 0, 10, "lit", 2); at(left + 5, 0, 11, "lit", 10);
				at(left + 1, 0, 11, of.Works); at(left + 2, 0, 11, "lampion"); at(left + 1, 0, 9, "rangement");
				at(left + 4, 0, 11, "enseigne", 2);
			}
		}
		// An open room, with what furnishes a house.
		{
			const auto at = [&](int x, int y, int z, const std::string& key, int meta = 0) { world.SetBlock(base + glm::ivec3(x - 28, y, z - 1), session.Blocks().Find(key), std::uint8_t(meta)); };
			for (int x = 0; x < 9; ++x) for (int z = 0; z < 4; ++z)
			{
				at(x, -1, z, "planches");
				at(x, 5, z, "planches");
				if (z == 3) for (int y = 0; y < 5; ++y) at(x, y, z, (x == 6 || x == 7) && (y == 1 || y == 2) ? "verre_blanc" : "enduit_blanc");
				else if (x % 4 == 0) at(x, 4, z, "poutre", 2);
			}
			for (int x : { 0, 8 }) for (int y = 0; y < 4; ++y) at(x, y, 0, "poutre", 1);
			for (int x : { 1, 2 }) at(x, 2, 2, "etagere", 2);
			at(1, 0, 2, "table"); at(1, 1, 2, "pot_clochelume"); at(2, 0, 2, "pot_plumeau"); at(3, 0, 2, "pot_fougere_givre"); at(4, 0, 2, "pot_fleur_cendre"); at(5, 0, 2, "pot_bouton_spore");
			at(3, 4, 1, "chaine"); at(3, 3, 1, "lustre");
			for (int y = 4; y > 0; --y) { at(6, y, 2, "rideau", 2 | 4 | 3 << 4); at(7, y, 2, "rideau", 2 | 3 << 4); }
			at(7, 0, 0, "trappe", 0); at(6, 0, 0, "trappe", 4);
		}
		// A loop of rails that climbs and comes down, and a pond.
		{
			const auto at = [&](int x, int y, int z, const std::string& key, int meta = 0) { world.SetBlock(base + glm::ivec3(x, y, z + 17), session.Blocks().Find(key), std::uint8_t(meta)); };
			for (int z = 0; z < 24; ++z) for (int x = 0; x < 17; ++x) for (int y = -4; y < 16; ++y) at(x, y, z, y < 0 ? "appareil" : "");
			for (int x = 4; x <= 12; ++x) for (int y = 0; y < std::min({ x - 3, 13 - x, 3 }); ++y) at(x, y, 1, "ocrelle");
			const auto rail = [&](int x, int z) { int y = 0; while (session.GetWorld().TraitsAt(base + glm::ivec3(x, y, z + 17)).Solid) ++y; at(x, y, z, (x + z) % 5 == 0 ? "rail_vif" : "rail"); };
			for (int x = 1; x <= 15; ++x) { rail(x, 1); rail(x, 9); }
			for (int z = 2; z <= 8; ++z) { rail(1, z); rail(15, z); }
			session.Vehicles().Put("wagonnet", glm::vec3(base + glm::ivec3(8, 0, 26)) + glm::vec3(0.5f, 0.1f, 0.5f), -1.5708f);
			for (int z = 12; z < 23; ++z) for (int x = 1; x < 16; ++x) { at(x, -1, z, "eau"); at(x, -2, z, "eau"); }
			session.Vehicles().Put("bateau", glm::vec3(base + glm::ivec3(8, 0, 34)), 0.6f);
		}
		int turn = 0;
		for (std::size_t id = 0; id < session.Items().Count(); id += 2, ++turn) { const Item& item = session.Items().Get(ItemId(id)); chest(turn % 4 == 3 ? 8 : 6 + 2 * (turn % 4), turn % 4 == 3 ? 2 : 0, turn % 4 == 3 ? 11 : 12).Add(item, item.Lifetime() > 0 ? 1 : 7 + turn * 3 % 60); }
		std::printf("base %d %d %d\n", base.x, base.y, base.z);
	}

	std::size_t GoalAt(const std::string& key)
	{
		std::size_t i = 0;
		while (i + 1 < Journal::All().size() && key != Journal::All()[i].Key) ++i;
		return i;
	}

	void TestZiplines()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_ziplines";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Ropes";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		glm::ivec3 high, low;
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			session.Creatures().Appearing = false;
			Player& player = session.GetPlayer();
			World& world = session.GetWorld();
			const auto tick = [&](int frames, const PlayerIntent& intent = {}) { for (int i = 0; i < frames; ++i) session.Update(intent, 1.0f / 60.0f); };
			// A lane in the air, a ledge at each end, one 10 blocks over the other.
			const glm::ivec3 at = BlockAt(player.GetBody().Position) + glm::ivec3(0, 30, 0);
			const auto ledge = [&](const glm::ivec3& middle) { for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) world.SetBlock(middle + glm::ivec3(x, -1, z), session.Blocks().Find("schiste")); world.SetBlock(middle, session.Blocks().Find("poteau_corde")); };
			for (int y = -2; y < 18; ++y) for (int z = -3; z <= 28; ++z) for (int x = -3; x <= 3; ++x) world.SetBlock(at + glm::ivec3(x, y, z), kAir);
			low = at;
			high = at + glm::ivec3(0, 10, 25);
			ledge(low);
			ledge(high);
			CHECK(world.GetBlock(low) == session.Blocks().Find("poteau_corde") && world.GetBlock(high) == session.Blocks().Find("poteau_corde"));
			const Item& rope = *session.Items().Find("corde");
			const auto stand = [&](const glm::ivec3& post) { player.GetBody().Position = glm::vec3(post) + glm::vec3(1.4f, 0.0f, 0.5f); player.GetBody().Velocity = glm::vec3(0.0f); };
			const auto use = [&](const glm::ivec3& post) { player.Open(Station::Zipline, post); tick(1); };
			player.Bag() = {};
			player.Bag().Add(rope, 1);
			stand(low);
			use(low);
			use(high);
			if (!session.Notice().starts_with("It takes")) std::printf("  told: %s\n", session.Notice().c_str());
			CHECK(player.Bag().CountOf(rope) == 1 && session.Notice().starts_with("It takes 2 Rope"));   // 27 blocks: two of them
			player.Bag().Add(rope, 4);
			use(high);
			CHECK(player.Bag().CountOf(rope) == 3 && !player.Carried);
			use(low);
			use(high);
			CHECK(player.Bag().CountOf(rope) == 3);   // there is one already
			const auto grab = [&](const glm::ivec3& post) { stand(post); player.Bag() = {}; use(post); };   // the goal reached gives ropes

			// Down: fast, and unhurt.
			grab(high);
			CHECK(player.Carried && !player.GetBody().Overlaps(world, player.GetBody().Position));
			const float vigour = player.Health().Vigour();
			float fastest = 0.0f;
			int down = 0, up = 0;
			for (; down < 900 && player.Carried; ++down) { tick(1); fastest = std::max(fastest, glm::length(player.GetBody().Velocity)); }
			CHECK(!player.Carried && fastest > 9.0f && glm::length(player.GetBody().Position - glm::vec3(low)) < 3.0f);
			tick(40);
			CHECK(player.GetBody().OnGround() && player.Health().Vigour() >= vigour - 0.5f);
			// Up: slower.
			grab(low);
			for (; up < 900 && player.Carried; ++up) tick(1);
			CHECK(up < 900 && up > down * 3 / 2 && glm::length(player.GetBody().Position - glm::vec3(high)) < 3.0f);
			std::printf("a zipline of 27 blocks, 10 down: %.1f s down, %.1f s up\n", float(down) / 60.0f, float(up) / 60.0f);
			// The jump lets go, but not the one still held from before.
			PlayerIntent jump;
			jump.Jump = true;
			stand(high);
			player.Bag() = {};
			player.Open(Station::Zipline, high);
			tick(5, jump);
			CHECK(player.Carried);
			tick(5);
			tick(1, jump);
			CHECK(!player.Carried && player.GetBody().Velocity.y > 3.0f);
			// Something built across stops it, and no rope goes through it.
			world.SetBlock(at + glm::ivec3(0, 5, 12), session.Blocks().Find("schiste"));
			world.SetBlock(at + glm::ivec3(0, 6, 12), session.Blocks().Find("schiste"));
			grab(high);
			tick(400);
			CHECK(!player.Carried);
			Ziplines none;
			CHECK(none.Allows(world, high, low, Body()) == Ziplines::Refusal::Blocked);
			CHECK(none.Allows(world, high, high + glm::ivec3(2, 0, 0), Body()) == Ziplines::Refusal::Short);
			CHECK(none.Allows(world, high, high + glm::ivec3(97, 0, 0), Body()) == Ziplines::Refusal::Long);
			world.SetBlock(at + glm::ivec3(0, 5, 12), kAir);
			world.SetBlock(at + glm::ivec3(0, 6, 12), kAir);
			// Put away while someone hangs from it: they are found by the post again.
			grab(high);
			tick(40);
			CHECK(player.Carried);
			session.Save();
		}
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			session.Creatures().Appearing = false;
			Player& player = session.GetPlayer();
			CHECK(glm::length(player.GetBody().Position - glm::vec3(high)) < 4.0f);
			player.Bag() = {};
			player.Open(Station::Zipline, high);
			session.Update({}, 1.0f / 60.0f);
			CHECK(player.Carried);
			// A post that goes gives its ropes back, and lets go of who was there.
			player.Bag() = {};
			session.GetWorld().Break(low);
			session.Update({}, 1.0f / 60.0f);
			CHECK(!player.Carried && player.Bag().CountOf(*session.Items().Find("corde")) == 2);
			player.Bag() = {};
			player.Open(Station::Zipline, high);
			session.Update({}, 1.0f / 60.0f);
			CHECK(!player.Carried);
		}
		std::filesystem::remove_all(folder);
	}

	void TestCragfleece()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_cragfleece";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Friends";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			Population& creatures = session.Creatures();
			creatures.Appearing = false;
			Player& player = session.GetPlayer();
			const glm::ivec3 at = BlockAt(player.GetBody().Position);
			for (int y = -1; y < 26; ++y) for (int z = -5; z <= 5; ++z) for (int x = -5; x <= 5; ++x) session.GetWorld().SetBlock(at + glm::ivec3(x, y, z), y < 0 ? session.Blocks().Find("schiste") : kAir);
			for (int i = 0; i < 30; ++i) session.Update({}, 1.0f / 60.0f);
			// Won over with Peak Flowers. Off a height on its back, nothing hurts.
			player.Yaw = 0.0f;
			player.Pitch = -0.35f;   // it is lower than the eye
			player.Bag() = {};
			player.Bag().Add(*session.Items().Find("fleur_cime"), 3);
			Creature& crag = creatures.Add(*creatures.Find("toison_cime"), player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.2f));
			PlayerIntent use, down;
			use.Use = down.Dive = true;
			const auto greet = [&] { for (int i = 0; i < 2; ++i) session.Update({}, 1.0f / 60.0f); crag.GetBody().Position = player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.2f); session.Update(use, 1.0f / 60.0f); };
			for (int i = 0; i < 3; ++i) { CHECK(!crag.IsFriend()); greet(); }
			CHECK(crag.IsFriend());
			greet();
			CHECK(player.Riding() && creatures.Ridden == &crag);
			const float vigour = player.Health().Vigour();
			player.GetBody().Position.y += 20.0f;
			for (int i = 0; i < 150; ++i) session.Update({}, 1.0f / 60.0f);
			CHECK(player.Riding() && player.GetBody().OnGround() && player.Health().Vigour() >= vigour - 0.01f);
			for (int i = 0; i < 3 && !session.Update(down, 1.0f / 60.0f); ++i) wait(session);
			CHECK(!player.Riding());
		}
		std::filesystem::remove_all(folder);
	}

	void TestFriends()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_friends";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.World = "Friends";
		options.Seed = 42;
		options.ViewDistance = 2;
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 6000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(1)); };
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			Population& creatures = session.Creatures();
			creatures.Appearing = false;
			Player& player = session.GetPlayer();
			const auto clear = [&]   // an open floor, wherever the game starts
			{
				const glm::ivec3 at = BlockAt(player.GetBody().Position);
				for (int y = -1; y < 9; ++y) for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x) session.GetWorld().SetBlock(at + glm::ivec3(x, y, z), y < 0 ? session.Blocks().Find("schiste") : kAir);
			};
			clear();
			for (int i = 0; i < 30; ++i) session.Update({}, 1.0f / 60.0f);
			Creature& walker = creatures.Add(*creatures.Find("arpenteur"), player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.2f));
			player.Yaw = player.Pitch = 0.0f;
			player.Bag() = {};   // whatever the plants cut just now have left
			player.Bag().Add(*session.Items().Find("epi_thermelle"), 5);
			PlayerIntent use;
			use.Use = true;
			const auto meet = [&]
			{
				walker.GetBody().Position = player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.2f);
				session.Update({}, 1.0f / 60.0f);
				session.Update(use, 1.0f / 60.0f);
				session.Update(use, 1.0f / 60.0f);                     // held: once
			};
			meet(); meet();
			CHECK(!walker.IsFriend() && player.Bag().CountOf(*session.Items().Find("epi_thermelle")) == 3);
			meet();
			CHECK(walker.IsFriend() && creatures.Friends() == 1);
			walker.GetBody().Position = player.GetBody().Position + glm::vec3(7.0f, 0.0f, 0.0f);
			for (int i = 0; i < 240; ++i) session.Update({}, 1.0f / 60.0f);
			CHECK(glm::length(walker.GetBody().Position - player.GetBody().Position) < 5.5f);   // it comes along

			meet();
			CHECK(player.Riding() && creatures.Ridden == &walker);
			const glm::vec3 from = player.GetBody().Position;
			wait(session);
			PlayerIntent ride;
			ride.Walk = { 0, 1 };
			for (int i = 0; i < 50; ++i) if (!session.Update(ride, 1.0f / 60.0f)) wait(session);
			const float gone = glm::length(player.GetBody().Position - from);
			CHECK(gone > 5.0f && glm::length(walker.GetBody().Position - player.GetBody().Position) < 0.3f);
			wait(session);
			PlayerIntent down;
			down.Dive = true;
			session.Update(down, 1.0f / 60.0f);
			CHECK(!player.Riding() && !creatures.Ridden && player.GetBody().Height < 1.8f);

			// Ctrl and use: one order after the other. A collar, better ones only. The whistle.
			PlayerIntent order = use;
			order.Dive = true;
			const auto tell = [&] { walker.GetBody().Position = player.GetBody().Position + glm::vec3(0.0f, 0.0f, -2.2f); session.Update({}, 1.0f / 60.0f); session.Update(order, 1.0f / 60.0f); };
			tell();
			CHECK(walker.Tie.Does == Bond::Order::Wait && !player.Riding());
			tell();
			CHECK(walker.Tie.Does == Bond::Order::Guard);
			const Inventory kept = player.Bag();
			const auto hold = [&](const char* key, int count = 1) { player.Bag() = {}; player.Bag().Add(*session.Items().Find(key), count); };
			hold("collier_verdine");
			meet();
			CHECK(walker.Tie.Collar == 2 && player.Bag().Held().Empty());
			hold("collier_ferrane");
			meet();
			CHECK(walker.Tie.Collar == 2 && !player.Bag().Held().Empty());
			walker.GetBody().Position = player.GetBody().Position + glm::vec3(7.0f, 0.0f, 0.0f);
			hold("sifflet");
			player.Pitch = 1.2f;                                       // at the sky
			for (int i = 0; i < 90; ++i) session.Update({}, 1.0f / 60.0f);
			for (int i = 0; i < 3; ++i) session.Update(use, 1.0f / 60.0f);
			CHECK(walker.Tie.Does == Bond::Order::Follow && glm::length(walker.GetBody().Position - player.GetBody().Position) < 4.0f);
			player.Pitch = 0.0f;

			// A pool, and a Mossback to ride in it.
			clear();
			{
				const glm::ivec3 at = BlockAt(player.GetBody().Position);
				for (int y = 0; y < 8; ++y) for (int z = -8; z <= 8; ++z) for (int x = -8; x <= 8; ++x) session.GetWorld().SetBlock(at + glm::ivec3(x, y, z), session.Blocks().Find(std::max(std::abs(x), std::abs(z)) == 8 ? "schiste" : "eau"));
			}
			session.Update({}, 1.0f / 60.0f);
			Creature& moss = creatures.Add(*creatures.Find("dos_mousse"), player.GetBody().Position + glm::vec3(0.0f, 1.2f, -2.2f));
			walker.GetBody().Position = player.GetBody().Position + glm::vec3(0.0f, 9.0f, 5.0f);
			const auto swimUp = [&](const PlayerIntent& what) { moss.GetBody().Position = player.GetBody().Position + glm::vec3(0.0f, 1.2f, -2.2f); session.Update({}, 1.0f / 60.0f); session.Update(what, 1.0f / 60.0f); };
			hold("herbe_mer", 3);
			for (int i = 0; i < 3; ++i) swimUp(use);
			CHECK(moss.IsFriend());
			swimUp(use);
			CHECK(player.Riding() && creatures.Ridden == &moss);
			const float breath = player.Health().Breath();
			PlayerIntent rise;
			rise.Jump = true;
			for (int i = 0; i < 40; ++i) session.Update(rise, 1.0f / 60.0f);
			CHECK(player.Riding() && player.GetBody().InFluid() && player.Health().Breath() >= breath - 0.5f);
			for (int i = 0; i < 240 && player.Riding(); ++i) session.Update(down, 1.0f / 60.0f);
			CHECK(!player.Riding() && !creatures.Ridden && player.GetBody().InFluid());
			clear();
			creatures.Dismiss(*creatures.Find("dos_mousse"));
			player.Bag() = kept;

			// A boat put there, got into, left, and taken back.
			{
				Fleet& fleet = session.Vehicles();
				walker.GetBody().Position += glm::vec3(0.0f, 0.0f, 6.0f);
				player.Pitch = -0.5f;
				Vehicle* boat = fleet.Put("bateau", player.GetBody().Position + glm::vec3(0.0f, 0.1f, -1.8f), 0.0f);
				for (int i = 0; i < 40; ++i) session.Update({}, 1.0f / 60.0f);
				session.Update(use, 1.0f / 60.0f);
				CHECK(player.Seated && fleet.Driven == boat && session.Goals().Progress(GoalAt("bateau")) == 1);
				session.Update({}, 1.0f / 60.0f);
				session.Update(down, 1.0f / 60.0f);
				CHECK(!player.Seated && !fleet.Driven && !player.GetBody().Overlaps(session.GetWorld(), player.GetBody().Position));
				const glm::vec3 way = glm::normalize(boat->GetBody().Position + glm::vec3(0.0f, 0.3f, 0.0f) - player.Eye());
				player.Yaw = std::atan2(-way.x, -way.z);
				player.Pitch = std::asin(way.y);
				for (int i = 0; i < 40; ++i) session.Update({}, 1.0f / 60.0f);
				PlayerIntent hit;
				hit.Break = true;
				session.Update(hit, 1.0f / 60.0f);
				CHECK(fleet.Count() == 0 && player.Bag().CountOf(*session.Items().Find("bateau")) == 1);
				player.Yaw = player.Pitch = 0.0f;
			}

			// The Pedlar: talks, takes no harm, and has other things tomorrow.
			for (int i = 0; i < 60; ++i) session.Update({}, 1.0f / 60.0f);     // the eye is down again
			player.GetBody().Position = from;
			player.GetBody().Velocity = glm::vec3(0.0f);
			walker.GetBody().Position = from + glm::vec3(5.0f, 0.0f, 5.0f);
			Creature& pedlar = creatures.Add(*creatures.Find("colporteur"), from + glm::vec3(0.0f, 0.0f, -2.2f));
			wait(session);
			session.Update({}, 1.0f / 60.0f);
			session.Update(use, 1.0f / 60.0f);
			CHECK(player.TakeOpened() == Station::Trade);
			creatures.Strike(pedlar, 500.0f, from);
			CHECK(pedlar.Alive());
			const auto today = session.Offers(Station::Trade);
			CHECK(today.size() == 6 && today == session.Offers(Station::Trade));
			++session.Day().Day;
			CHECK(today != session.Offers(Station::Trade) && session.Offers(Station::Press).size() > 20);
			--session.Day().Day;

			session.Travel(1, from, true);                             // it goes there too
			wait(session);
			CHECK(creatures.Friends() == 1 && creatures.Count() == 1 && glm::length(walker.GetBody().Position - player.GetBody().Position) < 6.0f);
		}
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			CHECK(session.Creatures().Friends() == 1);                 // and is still there the next time
		}
		std::filesystem::remove_all(folder);
	}

	// A game started with high callings: the talents are bought, kept, and do what they say.
	void TestGiftsAtWork()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests_dons";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.ViewDistance = 2;
		std::filesystem::create_directories(folder / options.World);
		std::ofstream(folder / options.World / "partie.txt") << "graine=1234\nterres=3\nvoies=5000 5000 5000\nsac=burin_coeur:1;flacon_souffle:4;sel_trempe:1\n";
		NoRenderer renderer;
		const auto wait = [](GameSession& session) { for (int i = 0; i < 4000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2)); };
		const auto talent = [](const char* key) { std::size_t i = 0; while (std::string(Talents::All()[i].Key) != key) ++i; return i; };
		{
			GameSession session(renderer, options, folder.string());
			wait(session);
			session.Creatures().Appearing = false;
			CHECK(session.Learnt().Rank(Calling::Delver) >= 12 && session.Gifts().Waiting(session.Learnt()) == 9);
			CHECK(session.Take(talent("roche")) && session.Take(talent("filon")));   // the second takes the place of the first
			CHECK(!session.CanTake(talent("roche")));                              // no salt left to go back
			Player& player = session.GetPlayer();
			World& world = session.GetWorld();
			player.Flying = true;
			const glm::ivec3 at = BlockAt(player.GetBody().Position) + glm::ivec3(0, 12, 0);
			player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f);
			player.Yaw = player.Pitch = 0.0f;                              // looks towards -z
			const BlockId iron = session.Blocks().Find("ferrane"), jade = session.Blocks().Find("verdine");
			for (int i = 0; i < 6; ++i) world.SetBlock(at + glm::ivec3(i % 2, 1 + i / 4, -3 - i), iron);
			world.SetBlock(at + glm::ivec3(-1, 1, -3), jade);
			PlayerIntent dig;
			dig.Break = true;
			for (int i = 0; i < 400 && world.GetBlock(at + glm::ivec3(0, 1, -3)) == iron; ++i) session.Update(dig, 1.0f / 60.0f);
			for (int i = 0; i < 60; ++i) session.Update({}, 1.0f / 60.0f);
			int left = 0;
			for (int i = 0; i < 6; ++i) left += world.GetBlock(at + glm::ivec3(i % 2, 1 + i / 4, -3 - i)) == iron;
			CHECK(left == 0 && world.GetBlock(at + glm::ivec3(-1, 1, -3)) == jade);
			CHECK(player.Bag().CountOf(*session.Items().Find("eclat_ferrane")) >= 12);

			// Crouching: the ore aimed at, and no other.
			for (int i = 0; i < 3; ++i) world.SetBlock(at + glm::ivec3(0, 1, -3 - i), iron);
			dig.Dive = true;
			for (int i = 0; i < 400 && world.GetBlock(at + glm::ivec3(0, 1, -3)) == iron; ++i) { player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f); player.GetBody().Velocity = glm::vec3(0.0f); session.Update(dig, 1.0f / 60.0f); }
			for (int i = 0; i < 60; ++i) session.Update({}, 1.0f / 60.0f);
			CHECK(world.GetBlock(at + glm::ivec3(0, 1, -3)) == kAir && world.GetBlock(at + glm::ivec3(0, 1, -4)) == iron && world.GetBlock(at + glm::ivec3(0, 1, -5)) == iron);
			for (int i = 0; i < 3; ++i) world.SetBlock(at + glm::ivec3(0, 1, -3 - i), kAir);
			player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f);

			// The hand is filled again: a tool that breaks, and the block looked at.
			{
				const Inventory before = player.Bag();
				const Item& pick = *session.Items().Find("burin_ferrane");
				world.SetBlock(at + glm::ivec3(0, 1, -3), iron);
				player.Bag() = {};
				player.Bag().Load("burin_ferrane:1:" + std::to_string(pick.Lifetime() - 1) + ";-:0;-:0;-:0;-:0;-:0;-:0;-:0;burin_ferrane:1:5;" + world.Blocks().Get(iron).Key() + ":7;", session.Items());
				player.Bag().Select(0);
				PlayerIntent work;
				work.Break = work.Dive = true;
				for (int i = 0; i < 400 && world.GetBlock(at + glm::ivec3(0, 1, -3)) == iron; ++i) { player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f); player.GetBody().Velocity = glm::vec3(0.0f); session.Update(work, 1.0f / 60.0f); }
				CHECK(player.Bag().Held().What == &pick && player.Bag().Held().Wear == 5 && player.Bag().CountOf(pick) == 1);
				CHECK(session.Notice().find("broke") != std::string::npos);
				world.SetBlock(at + glm::ivec3(0, 1, -3), iron);
				PlayerIntent take;
				take.Pick = true;
				session.Update({}, 1.0f / 60.0f);
				session.Update(take, 1.0f / 60.0f);
				CHECK(player.Bag().Held().What && player.Bag().Held().What->Key() == world.Blocks().Get(iron).Key());
				CHECK(player.Bag().Selected() > 0 && player.Bag().CountOf(pick) == 1);
				world.SetBlock(at + glm::ivec3(0, 1, -3), kAir);

				// A barrel: one press, one stack. The press that has just put it there does not count.
				const glm::ivec3 stands = at + glm::ivec3(0, 1, -3);
				const Item& dirt = *session.Items().Find("terreau");
				player.Bag() = {};
				player.Bag().Add(dirt, dirt.MaxStack() + 3);
				player.Bag().Select(0);
				PlayerIntent use;
				const auto press = [&](bool holds) { use.Use = holds; for (int i = 0; i < 6; ++i) { player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f); player.GetBody().Velocity = glm::vec3(0.0f); session.Update(use, 1.0f / 60.0f); } };
				use.Use = true;
				session.Update(use, 1.0f / 60.0f);
				world.SetBlock(stands, world.Blocks().Find("tonneau"));
				player.Bag() = {};
				player.Bag().Add(dirt, dirt.MaxStack() + 3);
				press(true);
				CHECK(session.ShelfAt(stands).IsEmpty() && player.Bag().CountOf(dirt) == dirt.MaxStack() + 3 && session.NoteAt(stands).find("Empty") == 0);
				press(false);
				press(true);
				CHECK(session.ShelfAt(stands).CountOf(dirt) == dirt.MaxStack() && player.Bag().CountOf(dirt) == 3 && session.NoteAt(stands).find("Holds") == 0);
				press(false);
				press(true);                                      // the hand is empty now
				CHECK(session.ShelfAt(stands).IsEmpty() && player.Bag().CountOf(dirt) == dirt.MaxStack() + 3);
				press(false);

				// Carried with all it holds, then put down: Ctrl and an empty hand. Nothing else is done with the arms full.
				world.SetBlock(stands, world.Blocks().Find("rangement"));
				session.ShelfAt(stands) = {};
				session.ShelfAt(stands).Add(dirt, 7);
				player.Bag() = {};
				use.Dive = true;
				press(true);
				CHECK(session.Carried().Any() && session.Carried().What()->Key() == "rangement" && world.GetBlock(stands) == kAir);
				press(true);                                      // the same press goes on
				CHECK(session.Carried().Any() && world.GetBlock(stands) == kAir);
				{
					Burden again;
					again.Load(session.Carried().Save(), session.Items());
					CHECK(again.Any() && again.Save() == session.Carried().Save() && again.Save().find("terreau:7") != std::string::npos);
					again.Load("-", session.Items());
					CHECK(!again.Any() && again.Save() == "-");
				}
				use.Dive = false;
				press(false);
				press(true);                                      // nothing to stand it on in the air
				CHECK(session.Carried().Any());
				press(false);
				world.SetBlock(stands + glm::ivec3(0, 0, -1), world.Blocks().Find("schiste"));
				press(false);
				press(true);
				CHECK(!session.Carried().Any() && world.BlockAt(stands).Key() == "rangement" && session.ShelfAt(stands).CountOf(dirt) == 7 && player.Bag().IsEmpty());
				press(false);
				session.ShelfAt(stands) = {};
				world.SetBlock(stands, kAir);
				world.SetBlock(stands + glm::ivec3(0, 0, -1), kAir);

				// A Display Stand shows one thing, with its wear, and gives it back.
				world.SetBlock(stands, world.Blocks().Find("presentoir"));
				{
					const Item &sword = *session.Items().Find("lame_ferrane"), &grain = *session.Items().Find("epi_thermelle");
					player.Bag() = {};
					player.Bag().Put({ &sword, 1, 7, 2 });
					use = {};
					press(false);
					press(true);
					CHECK(player.Bag().IsEmpty() && session.NoteAt(stands) == sword.Name() && Stands::Shown(session.ShelfAt(stands)) == &sword);
					press(false);
					CHECK(session.View(1.0f).Bodies.size() > 0);
					player.Bag().Add(grain, 5);                    // another one in hand: they change places
					press(true);
					CHECK(Stands::Shown(session.ShelfAt(stands)) == &grain && player.Bag().CountOf(grain) == 4 && player.Bag().CountOf(sword) == 1);
					CHECK(player.Bag().Last(sword)->Wear == 7 && player.Bag().Last(sword)->Temper == 2);
					press(false);
					use.Break = true;                              // what shows something does not break
					for (int i = 0; i < 200; ++i) session.Update(use, 1.0f / 60.0f);
					CHECK(world.BlockAt(stands).Key() == "presentoir" && session.Notice() == "Take what is on it first");
					use = {};
					Inventory full, stand;
					full.Add(dirt, dirt.MaxStack() * full.Slots());
					stand.Put({ &sword, 1 });
					CHECK(!Stands::Use(stand, full).Moved && Stands::Shown(stand) == &sword);
					Inventory nothing;
					CHECK(Stands::Use(stand, nothing).Moved && !Stands::Shown(stand) && nothing.CountOf(sword) == 1 && !Stands::Use(stand, full).Told.empty());
					session.ShelfAt(stands) = {};
				}
				// A Scarecrow is known as long as it stands, whichever half goes.
				{
					const glm::ivec3 far = stands + glm::ivec3(0, 0, -2);
					const BlockId floor = world.GetBlock(far - glm::ivec3(0, 1, 0));
					world.SetBlock(far - glm::ivec3(0, 1, 0), world.Blocks().Find("schiste"));
					for (const int half : { 0, 1 })
					{
						CHECK(session.Creatures().Guarded && !session.Creatures().Guarded(far));
						CHECK(world.SetBlock(far, world.Blocks().Find("epouvantail"), 2) && world.BlockAt(far + glm::ivec3(0, 1, 0)).Key() == "epouvantail");
						CHECK(session.Creatures().Guarded(far + glm::ivec3(10, 0, 10)) && session.NoteAt(far).find("24 blocks") != std::string::npos);
						world.SetBlock(far + glm::ivec3(0, half, 0), kAir);
						for (int i = 0; i < 3; ++i) session.Update({}, 1.0f / 60.0f);
						CHECK(world.GetBlock(far) == kAir && world.GetBlock(far + glm::ivec3(0, 1, 0)) == kAir && !session.Creatures().Guarded(far));
					}
					world.SetBlock(far - glm::ivec3(0, 1, 0), floor);
				}

				// A Training Dummy counts the blows and stays up; crouched, one takes it down.
				world.SetBlock(stands, world.Blocks().Find("mannequin"));
				CHECK(session.NoteAt(stands).find("Strike it") != std::string::npos);
				player.Bag() = {};
				use = {};
				use.Break = true;
				for (int i = 0; i < 180; ++i) session.Update(use, 1.0f / 60.0f);
				CHECK(player.Target().Hit && player.Target().Block == stands && world.BlockAt(stands).Key() == "mannequin");
				CHECK(session.Drills().Blows() >= 5 && session.Drills().Last() >= 2.0f);
				CHECK(std::abs(session.Drills().PerSecond() - session.Drills().Last() / 0.45f) < 0.25f * session.Drills().Last());
				CHECK(session.NoteAt(stands).find("a second") != std::string::npos);
				use = {};
				player.Bag().Add(*session.Items().Find("arc_verdine"), 1);
				player.Bag().Add(*session.Items().Find("fleche"), 5);
				use.Use = true;
				for (int i = 0; i < 90; ++i) session.Update(use, 1.0f / 60.0f);
				use.Use = false;
				for (int i = 0; i < 30; ++i) session.Update(use, 1.0f / 60.0f);
				CHECK(session.Drills().Blows() == 1 && session.Drills().Last() > 4.0f && world.BlockAt(stands).Key() == "mannequin");
				player.Bag() = {};
				use.Break = use.Dive = true;
				int dug = 0;
				for (const glm::vec3 still = player.GetBody().Position; world.GetBlock(stands) != kAir;)
				{
					session.Update(use, 1.0f / 60.0f);
					player.GetBody().Position = still;   // it flies: Dive takes it down
					if (++dug > 400) break;
				}
				CHECK(world.GetBlock(stands) == kAir && player.Bag().CountOf(*session.Items().Find("mannequin")) == 1);
				use = {};
				player.Bag() = {};
				press(false);

				// A ripe crop is picked and grows again; the button held, the next one too. A green one is left alone.
				const glm::ivec3 bed = stands - glm::ivec3(0, 1, 0);
				const BlockId under = world.GetBlock(bed), crop = world.Blocks().Find("thermelle");
				const Item& grain = *session.Items().Find("epi_thermelle");
				const auto grown = [&](int meta) { world.SetBlock(stands, kAir); world.SetBlock(bed, world.Blocks().Find("terreau")); CHECK(world.SetBlock(stands, crop, std::uint8_t(meta))); };
				player.Bag() = {};
				grown(1);
				press(true);
				CHECK(world.GetMeta(stands) == 1 && player.Bag().CountOf(grain) == 0);
				press(false);
				grown(CropBlock::kRipe);
				press(true);
				const int once = player.Bag().CountOf(grain);
				CHECK(once >= 2 && world.GetBlock(stands) == crop && world.GetMeta(stands) == 0 && player.Bag().CountOf(*session.Items().Find("thermelle")) <= 1);
				grown(CropBlock::kRipe);
				press(true);
				CHECK(player.Bag().CountOf(grain) >= once + 2 && world.GetMeta(stands) == 0);   // luck may add some
				press(false);
				player.Bag() = {};
				player.Bag().Add(dirt, dirt.MaxStack() * player.Bag().Slots());
				grown(CropBlock::kRipe);
				press(true);
				CHECK(world.GetMeta(stands) == CropBlock::kRipe && player.Bag().CountOf(grain) == 0);   // no room: it waits
				press(false);
				world.SetBlock(stands, kAir);
				world.SetBlock(bed, under);
				player.Bag() = before;
			}

			// A Sleeping Bag: the night goes by at once, but not in daylight nor beside a creature, and the camp stays where it was.
			{
				const Inventory before = player.Bag();
				const float hour = session.Day().Time;
				const int day = session.Day().Day;
				player.Bag() = {};
				player.Bag().Add(*session.Items().Find("couchage"), 1);
				player.Bag().Select(0);
				PlayerIntent lie;
				lie.Use = true;
				const auto night = [&](float time)
				{
					session.Day().Time = time;
					for (int i = 0; i < 90; ++i) session.Update({}, 1.0f / 60.0f);
					session.Update(lie, 1.0f / 60.0f);
					session.Update({}, 1.0f / 60.0f);
				};
				session.Creatures().Appearing = false;
				session.Creatures().Clear();
				night(0.5f);
				CHECK(session.Day().Day == day && session.Notice() == "It is not dark yet");
				night(0.95f);
				CHECK(session.Day().Day == day && session.Notice() == "Lie down on firm ground");   // it flies
				std::vector<std::pair<glm::ivec3, BlockId>> under;               // a floor for both of them
				for (int x = -5; x <= 5; ++x) for (int z = -5; z <= 5; ++z)
				{
					const glm::ivec3 there = at + glm::ivec3(x, -1, z);
					under.emplace_back(there, world.GetBlock(there));
					world.SetBlock(there, session.Blocks().Find("schiste"));
				}
				player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f);
				player.Flying = false;
				session.Creatures().Add(*session.Creatures().Find("grisou"), player.GetBody().Position + glm::vec3(3.0f, 0.5f, 0.0f));
				night(0.95f);
				CHECK(session.Day().Day == day && session.Notice() == "Creatures are too close to sleep");
				session.Creatures().Clear();
				night(0.95f);
				CHECK(session.Day().Day == day + 1 && session.Day().Night() < 0.2f && player.Bag().Held().Count == 1);
				session.Day().Time = hour;
				session.Day().Day = day;
				session.Creatures().Appearing = true;
				for (int i = 0; i < 70; ++i) session.Update({}, 1.0f / 60.0f);   // the hand is free again
				for (const auto& [there, block] : under) world.SetBlock(there, block);
				player.Flying = true;
				player.GetBody().Position = glm::vec3(at) + glm::vec3(0.5f, 0.0f, 0.5f);
				player.GetBody().Velocity = glm::vec3(0.0f);
				player.Bag() = before;
			}

			// A flask digs the rock, and leaves a chest alone.
			for (int x = -2; x <= 2; ++x) for (int y = 0; y < 4; ++y) world.SetBlock(at + glm::ivec3(x, y, -8), session.Blocks().Find("schiste"));
			world.SetBlock(at + glm::ivec3(1, 1, -7), session.Blocks().Find("rangement"));
			player.Bag().Select(1);
			PlayerIntent toss;
			toss.Use = true;
			session.Update(toss, 1.0f / 60.0f);
			for (int i = 0; i < 90; ++i) session.Update({}, 1.0f / 60.0f);
			int rock = 0;
			for (int x = -2; x <= 2; ++x) for (int y = 0; y < 4; ++y) rock += world.GetBlock(at + glm::ivec3(x, y, -8)) != kAir;
			CHECK(rock > 0 && rock < 17 && world.BlockAt(at + glm::ivec3(1, 1, -7)).Key() == "rangement");
			CHECK(player.Bag().CountOf(*session.Items().Find("flacon_souffle")) == 3);
		}
		{
			GameSession session(renderer, options, folder.string());
			CHECK(session.Gifts().Has(talent("filon")) && !session.Gifts().Has(talent("roche")));
		}
		std::filesystem::remove_all(folder);
	}

	void TestSession()
	{
		const std::filesystem::path folder = std::filesystem::temp_directory_path() / "strates_tests";
		std::filesystem::remove_all(folder);
		GameOptions options;
		options.ViewDistance = 2;
		options.Seed = 1234;
		glm::ivec3 mark;
		const auto run = [](GameSession& session, int frames) { for (int i = 0; i < frames; ++i) { session.Update({}, 1.0f / 60.0f); std::this_thread::sleep_for(std::chrono::milliseconds(2)); } };
		NoRenderer renderer;
		{
			GameSession session(renderer, options, folder.string());
			for (int i = 0; i < 4000 && !session.Update({}, 1.0f / 60.0f); ++i) std::this_thread::sleep_for(std::chrono::milliseconds(2));
			run(session, 300);
			CHECK(session.GetPlayer().GetBody().OnGround());
			CHECK(renderer.Vertices > 1000);
			mark = BlockAt(session.GetPlayer().GetBody().Position) + glm::ivec3(3, 6, 0);
			CHECK(session.GetWorld().SetBlock(mark, session.Blocks().Find("vitrail")));
			const int before = renderer.Uploads;
			run(session, 100);
			CHECK(renderer.Uploads > before);   // the change reached the screen

			// A crafting table makes things out of the chests close to it, and only of those.
			const glm::ivec3 table = mark + glm::ivec3(0, 3, 0), close = table + glm::ivec3(5, 0, 0), away = table + glm::ivec3(-9, 0, 0);
			session.GetWorld().SetBlock(table, session.Blocks().Find("presse"));
			for (const glm::ivec3& at : { close, away }) { session.GetWorld().SetBlock(at, session.Blocks().Find("rangement")); session.ShelfAt(at).Add(*session.Items().Find("planches"), 40); }
			const Item& planks = *session.Items().Find("planches");
			StorageNetwork& near = session.NetworkAt(table);
			CHECK(near.Chests() == 1 && near.CountOf(planks) == 40);
			const Recipe* made = nullptr;
			for (const Recipe* recipe : session.Offers(Station::Press)) if (recipe->Pile.size() == 1 && recipe->Pile[0].What == &planks) made = recipe;
			CHECK(made != nullptr);
			Inventory empty;
			CHECK(!made || (near.Make(*made, empty) && near.CountOf(planks) == 40 - made->Pile[0].Count && empty.CountOf(*made->Result) == made->Count));
			CHECK(session.ShelfAt(away).CountOf(planks) == 40);
			// From the bag to the chest close by, not to the one too far.
			{
				Player& owner = session.GetPlayer();
				const glm::vec3 stood = owner.GetBody().Position;
				const Inventory had = owner.Bag();
				owner.GetBody().Position = glm::vec3(table) + 0.5f;
				owner.Bag().Load("planches:5;-:0;-:0;-:0;-:0;-:0;-:0;-:0;planches:12;schiste:4;", session.Items());
				const int kept = session.ShelfAt(close).CountOf(planks);
				CHECK(session.ChestsBy(owner.GetBody().Position).size() == 1);
				session.PutAway();
				CHECK(session.ShelfAt(close).CountOf(planks) == kept + 12 && session.ShelfAt(away).CountOf(planks) == 40);
				CHECK(owner.Bag().CountOf(planks) == 5 && owner.Bag().CountOf(*session.Items().Find("schiste")) == 4);
				CHECK(session.Notice() == "12 things put away in 1 chest");
				owner.Bag() = had;
				owner.GetBody().Position = stood;
			}
			session.ShelfAt(close) = {};
			session.GetWorld().Break(close);
			CHECK(session.NetworkAt(table).Chests() == 0);                 // known at once
			// A barrel does as a chest: a puller empties it, a conveyor fills another, a table near by uses them.
			{
				World& world = session.GetWorld();
				const glm::ivec3 line = table + glm::ivec3(0, 6, 0);
				const auto set = [&](int x, const char* key) { return world.SetBlock(line + glm::ivec3(x, 0, 0), world.Blocks().Find(key)); };
				CHECK(set(0, "tonneau") && set(1, "tireur") && set(2, "convoyeur") && set(3, "convoyeur") && set(4, "tonneau"));
				const Item& wood = *session.Items().Find("planches");
				const Item& other = *session.Items().Find("eclat_ferrane");
				session.ShelfAt(line).Add(wood, 9);
				for (int i = 0; i < 60 * 12; ++i) session.Update({}, 1.0f / 60.0f);
				CHECK(session.ShelfAt(line).IsEmpty() && session.ShelfAt(line + glm::ivec3(4, 0, 0)).CountOf(wood) == 9);
				StorageNetwork& by = session.NetworkAt(table);
				CHECK(by.Chests() == 2 && by.CountOf(wood) == 9);
				Inventory own;
				const auto& all = session.Recipes().All();
				const auto stick = std::find_if(all.begin(), all.end(), [&](const Recipe& r) { return r.Pile.size() == 1 && r.Pile[0].What == &wood && r.Pile[0].Count <= 9; });
				CHECK(stick != all.end() && by.Make(*stick, own) && !own.IsEmpty() && by.CountOf(wood) == 9 - stick->Pile[0].Count);
				// Something else at its door waits on the conveyor.
				session.ShelfAt(line).Add(other, 1);
				for (int i = 0; i < 60 * 5; ++i) session.Update({}, 1.0f / 60.0f);
				CHECK(session.ShelfAt(line + glm::ivec3(4, 0, 0)).CountOf(other) == 0);
				for (int x = 4; x >= 0; --x) world.SetBlock(line + glm::ivec3(x, 0, 0), kAir);
			}

			// Each arm in its own way: the seconds it takes to bring down the same foe, held at that distance.
			Player& fighter = session.GetPlayer();
			session.Creatures().Appearing = false;
			fighter.Flying = true;
			fighter.GetBody().Position.y += 24.0f;
			fighter.Pitch = 0.0f;
			const Rune* rune = nullptr;
			const auto bring = [&](const std::string& key, float far, bool dazed)
			{
				Inventory& bag = fighter.Bag();
				bag.Select(7);
				while (!bag.Held().Empty()) bag.TakeOne(7);
				ItemStack arm;
				arm.What = session.Items().Find(key);
				arm.Count = 1;
				arm.Set = rune;
				bag.Put(arm);
				for (int i = 0; i < Inventory::kSlots; ++i) if (bag.At(i).What == arm.What) { bag.Swap(i, 7); break; }
				for (int i = 0; i < 70; ++i) session.Update({}, 1.0f / 60.0f);
				const CreatureKind& kind = *session.Creatures().Find("chauffeur");
				Creature& foe = session.Creatures().Add(kind, fighter.GetBody().Position);
				PlayerIntent strike;
				strike.Break = true;
				float time = 0.0f;
				for (; time < 8.0f && session.Creatures().CountOf(kind) > 0; time += 1.0f / 60.0f)
				{
					foe.GetBody().Position = fighter.Eye() + fighter.Forward() * far - glm::vec3(0.0f, 1.0f, 0.0f);
					if (dazed) foe.Daze(fighter.Eye(), 1.0f);
					session.Update(strike, 1.0f / 60.0f);
				}
				if (time >= 8.0f) { foe.Strike(9999.0f, {}); session.Update({}, 1.0f / 60.0f); }
				return time;
			};
			const float sword = bring("lame_ferrane", 2.4f, false), spear = bring("lance_ferrane", 2.4f, false), dagger = bring("dague_ferrane", 2.4f, false), maul = bring("masse_ferrane", 2.4f, false);
			const float reeling = bring("dague_ferrane", 2.4f, true), far = bring("lance_ferrane", 5.2f, false), missed = bring("lame_ferrane", 5.2f, false);
			std::printf("to bring down a Stoker: sword %.1f s, spear %.1f, dagger %.1f (%.1f reeling), maul %.1f; from afar: spear %.1f, sword %.1f\n", sword, spear, dagger, reeling, maul, far, missed);
			for (const float time : { spear, dagger, maul }) CHECK(time > sword * 0.75f && time < sword * 1.6f);   // none makes the others useless
			CHECK(reeling < dagger * 0.6f && far < 8.0f && missed >= 8.0f);
			// With a rune, in the game itself: sooner again, and vigour comes back.
			const auto runed = [&](const char* key) { rune = dynamic_cast<const Rune*>(session.Items().Find(key)); const float time = bring("lame_ferrane", 2.4f, false); rune = nullptr; return time; };
			CHECK(runed("rune_vive") < sword * 0.92f);
			CHECK(runed("rune_feu") <= sword);
			fighter.Health().Restore(40.0f, 90.0f);
			bring("lame_ferrane", 2.4f, false);
			const float alone = fighter.Health().Vigour() - 40.0f;
			fighter.Health().Restore(40.0f, 90.0f);
			runed("rune_avide");
			CHECK(fighter.Health().Vigour() - 40.0f > alone + 2.0f);
			fighter.Flying = false;
			fighter.GetBody().Position.y -= 24.0f;
		}
		{
			GameSession session(renderer, options, folder.string());
			for (int i = 0; i < 4000 && !session.GetWorld().IsLoaded(mark); ++i) { session.Update({}, 1.0f / 60.0f); std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
			CHECK(session.GetWorld().BlockAt(mark).Key() == "vitrail");   // still there after coming back
			CHECK(session.GetPlayer().Bag().CountOf(*session.Items().Find("lampion")) == 12);
		}
		std::filesystem::remove_all(folder);
	}

	void Timings(const Fixture& f)
	{
		const TerraceGenerator generator(f.Blocks, 42);
		ColumnNeighbourhood around;
		const double generate = Milliseconds([&] { for (int i = 0; i < 9; ++i) around[std::size_t(i)] = generator.Generate({ i % 3 - 1, i / 3 - 1 }); }) / 9.0;
		std::array<std::shared_ptr<const SectionLight>, kSectionsHigh> light;
		const double lit = Milliseconds([&] { for (int i = 0; i < 10; ++i) light = BuildLight(around, f.Blocks.TraitsTable()); }) / 10.0;
		std::size_t vertices = 0;
		const double meshed = Milliseconds([&] { for (int s = 0; s < kSectionsHigh; ++s) vertices += BuildSectionMesh(around, s, f.Blocks).VertexCount(); });
		std::printf("a column: made in %.2f ms, lit in %.2f ms, meshed in %.2f ms (%zu triangles)\n", generate, lit, meshed, vertices / 2);
	}
}

int main(int argc, char** argv)
{
	const Fixture f;
	if (argc > 1 && std::string(argv[1]) == "--start") { SurveyStart(f); return 0; }
	if (argc > 1 && std::string(argv[1]).rfind("--tiles=", 0) == 0) { ShowTiles(f, argv[1] + 8); return 0; }
	if (argc > 1 && std::string(argv[1]).rfind("--icons=", 0) == 0) { ShowIcons(f, argv[1] + 8); return 0; }
	if (argc > 1 && std::string(argv[1]) == "--where") { SurveyWhere(f); return 0; }
	if (argc > 2 && std::string(argv[1]) == "--hollows") { ShowHollows(f, std::uint32_t(std::atoi(argv[2] + 7))); return 0; }
	if (argc > 2 && std::string(argv[1]).rfind("--relief=", 0) == 0) { ShowRelief(f, argv[1] + 9, std::uint32_t(std::atoi(argv[2] + 7))); return 0; }
	if (argc > 1 && std::string(argv[1]) == "--duels") { SurveyDuels(f); return 0; }
	if (argc > 2 && std::string(argv[1]).rfind("--find=", 0) == 0) { FindBlock(f, argv[1] + 7, std::uint32_t(std::atoi(argv[2] + 7)), argc > 3 ? argv[3] : ""); return 0; }
	if (argc > 1 && std::string(argv[1]).rfind("--workshop=", 0) == 0) { MakeWorkshop(argv[1] + 11); return 0; }
	// --part=1/3: a third of them, so that three can run at once; the timings only when all run together.
	const std::string only = argc > 1 ? argv[1] : "";
	const bool parted = only.size() == 10 && only.rfind("--part=", 0) == 0;
	const int part = parted ? only[7] - '1' : 0, parts = parted ? std::max(1, only[9] - '0') : 1;
	const std::function<void()> tests[] = {
		[&] { TestTiles(f); },
		[&] { TestGenerator(f); },
		[&] { TestLight(f); },
		[&] { TestMesh(f); },
		[&] { TestWorldRules(f); },
		[&] { TestPlayer(f); },
		[&] { TestInventory(f); },
		[&] { TestRecipes(f); },
		[&] { TestTools(f); },
		[&] { TestVitals(f); },
		[&] { TestCreatures(f); },
		[&] { TestCallings(); },
		[&] { TestVaults(f); },
		[&] { TestMantlesAndBoss(f); },
		[&] { TestCrops(f); },
		[&] { TestShelves(f); },
		[&] { TestBackpacks(f); },
		[&] { TestWardrobe(f); },
		[&] { TestFelling(f); },
		[&] { TestCrouch(f); },
		[&] { TestLostBags(f); },
		[&] { TestWeather(f); },
		[&] { TestSnow(f); },
		[&] { TestOutline(f); },
		[&] { TestSettings(); },
		[&] { TestNearMap(f); },
		[&] { TestWorldList(); },
		[&] { TestSounds(); },
		[&] { TestSling(f); },
		[&] { TestAtlas(); },
		[&] { TestFold(f); },
		[&] { TestTravel(); },
		[&] { TestGlideAndSkimmer(f); },
		[&] { TestWater(f); },
		[&] { TestHum(f); },
		[&] { TestLongFold(f); },
		[&] { TestLayers(f); },
		[&] { TestFriends(); },
		[&] { TestRuins(f); },
		[&] { TestTrinkets(f); },
		[&] { TestWard(f); },
		[&] { TestAngling(f); },
		[&] { TestBrews(f); },
		[&] { TestMeals(f); },
		[&] { TestArmour(f); },
		[&] { TestElites(f); },
		[&] { TestWays(); },
		[&] { TestSiege(f); },
		[&] { TestUnfired(f); },
		[&] { TestPaint(f); },
		[&] { TestLodgings(f); },
		[&] { TestPrices(f); },
		[&] { TestNight(f); },
		[&] { TestShield(f); },
		[&] { TestRunes(f); },
		[&] { TestKiln(f); },
		[&] { TestMolten(f); },
		[&] { TestKilnTrip(); },
		[&] { TestUndersong(f); },
		[&] { TestHamlets(f); },
		[&] { TestErrands(f); },
		[&] { TestTempering(f); },
		[&] { TestTierfolk(); },
		[&] { TestFreight(f); },
		[&] { TestNetwork(f); },
		[&] { TestBarrels(f); },
		[&] { TestTrash(f); },
		[&] { TestFishTrap(f); },
		[&] { TestRepairs(f); },
		[&] { TestRightTool(f); },
		[&] { TestWand(f); },
		[&] { TestDangerMarks(f); },
		[&] { TestReminders(f); },
		[&] { TestMakingMany(f); },
		[&] { TestBuilding(f); },
		[&] { TestCountries(f); },
		[&] { TestAutomation(f); },
		[&] { TestFarLife(f); },
		[&] { TestVehicles(f); },
		[&] { TestJournal(f); },
		[&] { TestGuide(f); },
		[&] { TestTips(f); },
		[&] { TestLandmarks(f); },
		[&] { TestSession(); },
		[&] { TestArchery(f); },
		[&] { TestTalents(); },
		[&] { TestGiftsAtWork(); },
		[&] { TestCasters(f); },
		[&] { TestOmens(); },
		[&] { TestWays(f); },
		[&] { TestFeel(f); },
		[&] { TestSea(f); },
		[&] { TestFriends(f); },
		[&] { TestHerds(f); },
		[&] { TestHollows(f); },
		[&] { TestGrowth(f); },
		[&] { TestOres(f); },
		[&] { TestLowerSaves(f); },
		[&] { TestOldLands(f); },
		[&] { TestDungeons(f); },
		[&] { TestHeights(f); },
		[&] { TestOldGeode(f); },
		[&] { TestWaningCrown(f); },
		[&] { TestCragfleece(); },
		[&] { TestZiplines(); },
		[&] { TestPins(); },
	};
	for (int i = 0; i < int(std::size(tests)); ++i)
	{
		if (i % parts != part) continue;
		try { tests[i](); }
		catch (const std::exception& error) { ++g_Checks; ++g_Failed; std::printf("  FAILED test %d stopped: %s\n", i, error.what()); }
	}
	if (!parted) Timings(f);
	std::printf("%d checks, %d failed\n", g_Checks, g_Failed);
	return g_Failed ? 1 : 0;
}
