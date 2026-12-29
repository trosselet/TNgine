#include "WorldGenerator.h"

#include <algorithm>
#include <cmath>

#include <Game/Render/SectionMesh.h>

#include "Ruins.h"

namespace Strates
{
	namespace
	{
		// Heights are kept for the column and a border, for slopes and for what overhangs from next door.
		constexpr int kBorder = Feature::kReach + 1;
		constexpr int kHeightSpan = kSectionSize + 2 * kBorder;
		std::size_t HeightIndex(int x, int z) { return std::size_t((x + kBorder) + (z + kBorder) * kHeightSpan); }

		int SlopeAt(const std::vector<int>& heights, int x, int z)
		{
			const int here = heights[HeightIndex(x, z)];
			return std::max({ here - heights[HeightIndex(x - 1, z)], here - heights[HeightIndex(x + 1, z)], here - heights[HeightIndex(x, z - 1)], here - heights[HeightIndex(x, z + 1)] });
		}
	}

	TerraceGenerator::TerraceGenerator(const BlockRegistry& blocks, std::uint32_t seed, int edition)
		: m_Seed(seed), m_Edition(edition), m_Land(seed + 1), m_Hills(seed + 2), m_Terraces(seed + 3), m_Warp(seed + 4), m_Heat(seed + 5), m_Damp(seed + 6), m_CaveA(seed + 7), m_Blocks(blocks), m_CaveB(seed + 8), m_Range(seed + 9), m_Peaks(seed + 10), m_Gorge(seed + 11),
		m_Bedrock(blocks.Find("fondement")), m_Deep(blocks.Find("nuitee")), m_Water(blocks.Find("eau")), m_Sand(blocks.Find("poudrelle")), m_Ice(blocks.Find("glace")), m_Snow(blocks.Find("givrine")), m_HighFlower(blocks.Find("fleur_cime")), m_HighGrass(blocks.Find("touffe_cime")), m_SeaBed(blocks, seed), m_Hollows(blocks, seed, edition >= 9), m_Dungeons(blocks, seed), m_Falls(blocks, seed)
	{
		for (const char* key : { "schiste", "ocrelle", "schiste", "rosepierre", "schiste", "bleuargile", "ocrelle", "rosepierre" }) m_Beds.push_back(blocks.Find(key));
		m_Veins = {
			{ blocks.Find("braisite"), 12, 90, 14, 14 }, { blocks.Find("verdine"), 10, 60, 9, 9 },
			{ blocks.Find("ferrane"), 5, 48, 8, 8 }, { blocks.Find("luminelle"), 4, 26, 4, 7 },
		};
		m_HighVeins = { { blocks.Find("braisite"), 70, 190, 18, 13 }, { blocks.Find("ferrane"), 50, 190, 18, 9 }, { blocks.Find("verdine"), 90, 190, 9, 8 } };

		const BlockId moss = blocks.Find("tapis"), soil = blocks.Find("terreau"), frost = blocks.Find("givrine");
		const auto tree = std::make_shared<LayeredTree>(blocks, 7, 12), bush = std::make_shared<LayeredTree>(blocks, 5, 7);
		const auto reed = std::make_shared<LanternReed>(blocks);
		const auto grass = std::make_shared<Tuft>(blocks, "frisette"), bell = std::make_shared<Tuft>(blocks, "clochelume");
		const auto cairn = std::make_shared<Cairn>(blocks, "ocrelle"), coldCairn = std::make_shared<Cairn>(blocks, "schiste");

		m_Biomes.push_back({ "Aigue Meadow", moss, soil, { 0.42f, 0.82f, 0.68f }, 0.0f, 0.1f, { { tree, 0.25f, 11 }, { grass, 0.16f, 1 }, { bell, 0.006f, 1 }, { coldCairn, 0.04f, 23 } } });
		m_Biomes.push_back({ "Slatewood Stand", moss, soil, { 0.30f, 0.68f, 0.64f }, -0.1f, 0.6f, { { tree, 0.75f, 8 }, { grass, 0.08f, 1 }, { bell, 0.02f, 1 } } });
		m_Biomes.push_back({ "Coral Scrub", moss, soil, { 0.98f, 0.66f, 0.42f }, 0.55f, -0.1f, { { bush, 0.35f, 13 }, { grass, 0.22f, 1 }, { cairn, 0.12f, 19 } } });
		m_Biomes.push_back({ "Flutereed Marsh", moss, soil, { 0.58f, 0.60f, 0.86f }, 0.35f, 0.65f, { { reed, 0.55f, 7 }, { grass, 0.20f, 1 }, { bell, 0.03f, 1 } }, Fall::Spores });
		m_Biomes.push_back({ "Coral Dunes", m_Sand, m_Sand, { 0.95f, 0.78f, 0.45f }, 0.6f, -0.65f, { { cairn, 0.20f, 17 } }, Fall::Dust });
		m_Biomes.push_back({ "Rime Heath", frost, soil, { 0.72f, 0.78f, 0.98f }, -0.6f, 0.0f, { { bush, 0.18f, 14 }, { coldCairn, 0.15f, 18 } }, Fall::Rime });
		// ---- The far countries, last (kOldCountries) ----
		const BlockId ash = blocks.Find("cendre"), salt = blocks.Find("sel");
		const auto ember = std::make_shared<Tuft>(blocks, "fleur_cendre"), fern = std::make_shared<Tuft>(blocks, "fougere_givre"), button = std::make_shared<Tuft>(blocks, "bouton_spore");
		const auto columns = std::make_shared<StoneColumns>(blocks, "basalte", "brasier");
		const auto spire = std::make_shared<Spire>(blocks, "glace", 5, 13), crystal = std::make_shared<Spire>(blocks, "cristal_sel", 2, 6);
		const auto parasol = std::make_shared<Parasol>(blocks);
		m_Biomes.push_back({ "Cinder Barrens", ash, ash, { 0.62f, 0.44f, 0.40f }, 0.85f, 0.30f, { { columns, 0.55f, 13 }, { ember, 0.03f, 1 } }, Fall::Dust, ash });
		m_Biomes.push_back({ "Shiver Fields", frost, frost, { 0.70f, 0.88f, 1.0f }, -0.55f, -0.65f, { { spire, 0.45f, 11 }, { fern, 0.06f, 1 } }, Fall::Rime, frost, true });
		m_Biomes.push_back({ "Parasol Wood", moss, soil, { 0.52f, 0.74f, 0.86f }, -0.60f, 0.70f, { { parasol, 0.70f, 10 }, { button, 0.05f, 1 }, { grass, 0.10f, 1 } }, Fall::Spores });
		m_Biomes.push_back({ "Salt Pans", salt, salt, { 0.96f, 0.84f, 0.86f }, 0.10f, -0.70f, { { crystal, 0.40f, 12 } }, Fall::Dust, salt });
		m_Landmarks = MakeLandmarks(blocks);
		m_Lookout = MakeLookout(blocks);
		m_Commons = std::make_unique<Commons>(blocks);
		const glm::ivec2 doors[4] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
		for (std::size_t i = 0; i < 4; ++i) m_Houses[i] = std::make_unique<TierHouse>(blocks, doors[i]);
		const auto vault = std::make_shared<SunkenVault>(blocks);
		const auto belfry = std::make_shared<BrokenBelfry>(blocks);
		const auto well = std::make_shared<DrownedWell>(blocks);
		for (Biome& biome : m_Biomes)
		{
			biome.Growths.push_back({ vault, 0.55f, 73, true });
			biome.Growths.push_back({ belfry, 0.60f, 113 });
			biome.Growths.push_back({ well, 0.60f, 131, true });
		}
		// What can be sown at home, each in its climate. Added last: nothing else moves.
		const auto wild = [&](const char* plant, float chance, std::initializer_list<const char*> countries)
		{
			const auto tuft = std::make_shared<Tuft>(blocks, plant);
			for (Biome& biome : m_Biomes) for (const char* name : countries) if (biome.Name == name) biome.Growths.push_back({ tuft, chance, 1 });
		};
		wild("racine_sauvage", 0.004f, { "Aigue Meadow", "Slatewood Stand" });
		wild("courge_sauvage", 0.005f, { "Flutereed Marsh", "Parasol Wood" });
		wild("piment_sauvage", 0.004f, { "Coral Scrub", "Coral Dunes", "Cinder Barrens" });
		wild("baie_sauvage", 0.005f, { "Rime Heath", "Shiver Fields" });
	}

	TerraceGenerator::Climate TerraceGenerator::ClimateAt(int x, int z) const
	{
		constexpr std::size_t kOldCountries = 6;
		constexpr float kFar = 900.0f;
		const float away = m_Edition >= 2 ? kFar : glm::length(glm::vec2(float(x), float(z))) + 160.0f * m_Warp.At(float(x) / 90.0f, float(z) / 90.0f);
		return { m_Heat.Fractal(float(x) / 420.0f, float(z) / 420.0f, 2) * 1.6f, m_Damp.Fractal(float(x) / 340.0f, float(z) / 340.0f, 2) * 1.6f, away >= kFar ? m_Biomes.size() : kOldCountries };
	}

	const Biome& TerraceGenerator::BiomeAt(int x, int z) const
	{
		const Climate climate = ClimateAt(x, z);
		const Biome* best = &m_Biomes.front();
		float nearest = 1e9f;
		for (std::size_t i = 0; i < climate.Countries; ++i)
		{
			const Biome& biome = m_Biomes[i];
			const float dh = climate.Heat - biome.Heat, dd = climate.Damp - biome.Damp;
			if (dh * dh + dd * dd < nearest) { nearest = dh * dh + dd * dd; best = &biome; }
		}
		return *best;
	}

	glm::vec3 TerraceGenerator::PlantColorAt(int x, int z) const
	{
		// Every country's colour, the closest climates weighing the most: no hard border.
		const Climate climate = ClimateAt(x, z);
		glm::vec3 sum(0.0f);
		float total = 0.0f;
		for (std::size_t i = 0; i < climate.Countries; ++i)
		{
			const Biome& biome = m_Biomes[i];
			const float dh = climate.Heat - biome.Heat, dd = climate.Damp - biome.Damp;
			const float near = 1.0f / (0.004f + dh * dh + dd * dd), weight = near * near;
			sum += biome.PlantColor * weight;
			total += weight;
		}
		return sum / total;
	}

	int TerraceGenerator::GroundHeight(int x, int z) const
	{
		const float fx = float(x), fz = float(z);
		const float land = m_Land.Fractal(fx / 380.0f, fz / 380.0f, 3);
		const float hills = m_Hills.Fractal(fx / 95.0f, fz / 95.0f, 3);
		const float rise = glm::smoothstep(-0.05f, 0.55f, land);
		float smooth = 45.0f + land * 26.0f + hills * (5.0f + 22.0f * rise);

		const bool steep = Ranges();
		float range = 0.0f, gorge = 0.0f;
		if (steep)
		{
			// Ranges: high ground first, then sharp crests on it. None straight out of the sea.
			const float high = m_Range.Fractal(fx / 400.0f, fz / 400.0f, 2);
			range = glm::smoothstep(-0.10f, 0.26f, high) * glm::smoothstep(-0.22f, 0.02f, land);
			// Tables of rock in the low country, one or two storeys over it, with a short slope on one side at least.
			const float table = m_Peaks.Fractal(fx / 190.0f + 71.3f, fz / 190.0f - 18.9f, 2), dry = glm::smoothstep(-0.16f, 0.04f, land);
			smooth += dry * (17.0f * glm::smoothstep(0.06f, 0.11f, table) + 15.0f * glm::smoothstep(0.24f, 0.29f, table));
			if (range > 0.0f)
			{
				const float crest = 1.0f - std::min(1.0f, 1.9f * std::abs(m_Peaks.Fractal(fx / 170.0f, fz / 170.0f, 3)));
				smooth += range * (20.0f + 105.0f * crest * crest);
			}
			// Gorges: long cracks with a river at the bottom, the deeper the higher the land they go through.
			const float crack = std::abs(m_Gorge.Fractal(fx / 330.0f, fz / 330.0f, 2));
			gorge = (1.0f - glm::smoothstep(0.018f, 0.055f, crack)) * glm::smoothstep(-0.18f, 0.0f, high) * glm::smoothstep(-0.12f, 0.0f, land);
		}

		// Steps: flat ground, then a short cliff. How tall a step is changes from place to place.
		const float strength = glm::smoothstep(-0.35f, 0.25f, m_Terraces.At(fx / 210.0f, fz / 210.0f));
		const float step = 6.0f;
		const float level = smooth / step, base = std::floor(level);
		const float terraced = (base + glm::smoothstep(0.62f, 0.92f, level - base)) * step;
		float height = std::clamp(glm::mix(smooth, terraced, strength), 6.0f, 104.0f);
		if (range > 0.0f)
		{
			// Up there the steps are walls.
			constexpr float kWall = 17.0f;
			const float ledge = smooth / kWall, under = std::floor(ledge);
			height = glm::mix(height, glm::mix(smooth, (under + glm::smoothstep(0.55f, 0.90f, ledge - under)) * kWall, 0.35f + 0.5f * strength), std::min(1.0f, range * 2.5f));
		}
		if (gorge > 0.0f) height = std::min(height, glm::mix(height, float(kSeaLevel) - 5.0f, gorge));
		return std::clamp(int(std::lround(height)), 6, kWorldHeight - 24);
	}

	BlockId TerraceGenerator::RockAt(int x, int y, int z, float warp) const
	{
		if (y < 22 + int(warp * 3.0f)) return m_Deep;
		const int bed = int(std::floor((float(y) + warp * 5.0f) / 4.0f));
		(void)x; (void)z;
		return m_Beds[std::size_t(bed) % m_Beds.size()];
	}

	ColumnData TerraceGenerator::Generate(ColumnPos at) const
	{
		ColumnBuilder out(at);
		const glm::ivec3 origin = out.Origin();

		std::vector<int> heights(std::size_t(kHeightSpan * kHeightSpan));
		for (int z = -kBorder; z < kSectionSize + kBorder; ++z)
			for (int x = -kBorder; x < kSectionSize + kBorder; ++x) heights[HeightIndex(x, z)] = GroundHeight(origin.x + x, origin.z + z);

		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int wx = origin.x + x, wz = origin.z + z;
				const int ground = heights[HeightIndex(x, z)];
				const Biome& biome = BiomeAt(wx, wz);
				const glm::vec3 color = PlantColorAt(wx, wz);
				out.Tint()[std::size_t(x + z * kSectionSize)] = PackColor(color.r, color.g, color.b);

				const float warp = m_Warp.Fractal(float(wx) / 70.0f, float(wz) / 70.0f, 2);
				const bool shore = ground <= kSeaLevel + 1;
				const int cliff = SlopeAt(heights, x, z);
				const bool snowy = ground > kSnowLine + int(warp * 14.0f), bare = ground > std::max(104, kTreeLine + int(warp * 14.0f));   // never in older lands: they end at 104
				const int depth = bare && !snowy && cliff > 1 ? 0 : cliff > 2 ? 1 : 3 + int(HashCell(wx, 0, wz, m_Seed) & 1);   // cliffs show their beds
				for (int y = 0; y <= ground; ++y)
				{
					BlockId block = RockAt(wx, y, wz, warp);
					if (y == 0 || (y < 3 && (HashCell(wx, y, wz, m_Seed) & 3) > std::uint32_t(y))) block = m_Bedrock;
					else if (y > ground - depth) block = shore ? (biome.Beach != kAir ? biome.Beach : m_Sand) : y == ground ? snowy ? m_Snow : biome.Cover : biome.Soil;
					out.Set(x, y, z, block);
				}
				for (int y = ground + 1; y <= kSeaLevel; ++y) out.Set(x, y, z, biome.Frozen && y == kSeaLevel ? m_Ice : m_Water);
			}

		PlaceVeins(out);
		CarveCaves(out, heights);
		m_Hollows.Place(out, [this](int x, int z) { return GroundHeight(x, z); }, [this](int x, int z) { return OpensAt(x, z) && !OverDungeon(x, z, Hollows::kWidest + 3); });
		PlaceGrowths(out, heights);
		if (Heights())
		{
			PlaceHeights(out, heights);
			PlaceFalls(out);
		}
		m_SeaBed.Place(out, [&](int x, int z) { return heights[HeightIndex(x - origin.x, z - origin.z)]; },
			[&](int x, int z) { return m_Edition >= 4 || glm::length(glm::vec2(float(x), float(z))) >= 900.0f; });
		for (const Site& site : SitesNear(origin)) site.What->Place(out, site.Foot, [this](int x, int z) { return GroundHeight(x, z); }, site.Seed);
		PlaceHamlets(out);
		for (int sz = Dungeons::Square(origin.z); sz <= Dungeons::Square(origin.z + kSectionSize - 1); ++sz)
			for (int sx = Dungeons::Square(origin.x); sx <= Dungeons::Square(origin.x + kSectionSize - 1); ++sx)
				if (const auto dungeon = DungeonIn(sx, sz); dungeon && dungeon->Covers(std::clamp(dungeon->Corner.x, origin.x, origin.x + kSectionSize - 1), std::clamp(dungeon->Corner.z, origin.z, origin.z + kSectionSize - 1), 0)) m_Dungeons.Place(out, *dungeon);
		return out.Finish();
	}

	bool TerraceGenerator::OpensAt(int x, int z) const { return m_Edition >= 5 || glm::length(glm::vec2(float(x), float(z))) >= 940.0f; }

	std::optional<Dungeon> TerraceGenerator::DungeonIn(int squareX, int squareZ) const
	{
		return m_Dungeons.In(squareX, squareZ, [this](int x, int z) { return GroundHeight(x, z); }, [this](const Dungeon& dungeon)
		{
			constexpr int kHalf = Dungeon::kSize / 2;
			const glm::vec3 middle = glm::vec3(dungeon.Corner) + glm::vec3(float(kHalf), 0.0f, float(kHalf)), spawn = SpawnPoint();
			if (m_Edition < 6 && glm::length(glm::vec2(middle.x, middle.z)) < 980.0f) return false;
			if (glm::length(glm::vec2(middle.x - spawn.x, middle.z - spawn.z)) < 80.0f) return false;
			if (const auto hamlet = NearestHamlet(middle); hamlet && dungeon.Covers(hamlet->x, hamlet->z, Hamlet::kWide + Feature::kReach)) return false;
			const auto site = NearestSite(middle);
			return !site || !site->Covers(int(middle.x), int(middle.z), kHalf + Feature::kReach);
		});
	}

	bool TerraceGenerator::OverDungeon(int x, int z, int margin) const
	{
		for (int sz = Dungeons::Square(z - margin); sz <= Dungeons::Square(z + margin); ++sz)
			for (int sx = Dungeons::Square(x - margin); sx <= Dungeons::Square(x + margin); ++sx)
				if (const auto dungeon = DungeonIn(sx, sz); dungeon && dungeon->Covers(x, z, margin)) return true;
		return false;
	}

	bool TerraceGenerator::OverHollow(int x, int z) const
	{
		constexpr int kAside = Feature::kReach + 2;
		for (int sz = Hollows::Square(z - kAside); sz <= Hollows::Square(z + kAside); ++sz)
			for (int sx = Hollows::Square(x - kAside); sx <= Hollows::Square(x + kAside); ++sx)
				if (const auto hollow = HollowIn(sx, sz))
					if (std::max(std::abs(hollow->Middle.x - x), std::abs(hollow->Middle.z - z)) <= Hollows::kWidest + kAside) return true;
		return false;
	}

	std::optional<Hollow> TerraceGenerator::HollowIn(int squareX, int squareZ) const
	{
		const auto hollow = m_Hollows.In(squareX, squareZ, [this](int x, int z) { return GroundHeight(x, z); });
		return hollow && OpensAt(hollow->Middle.x, hollow->Middle.z) && !OverDungeon(hollow->Middle.x, hollow->Middle.z, Hollows::kWidest + 3) ? hollow : std::nullopt;
	}

	void TerraceGenerator::CarveCaves(ColumnBuilder& out, const std::vector<int>& heights) const
	{
		// Two noises near zero at once make a winding tunnel. Computed every 4 cells, then blended.
		constexpr int kCell = 4, kAcross = kSectionSize / kCell + 1;
		const glm::ivec3 origin = out.Origin();
		// In the ranges they go up with the ground; elsewhere they end at 70.
		const bool ranges = Ranges();
		int highest = 70;
		if (ranges) for (int z = 0; z < kSectionSize; ++z) for (int x = 0; x < kSectionSize; ++x) highest = std::max(highest, heights[HeightIndex(x, z)]);
		const int kHigh = highest / kCell + 2;
		std::vector<glm::vec2> field(std::size_t(kAcross * kAcross * kHigh));
		auto at = [&](int x, int y, int z) -> glm::vec2& { return field[std::size_t(x + z * kAcross + y * kAcross * kAcross)]; };
		for (int y = 0; y < kHigh; ++y)
			for (int z = 0; z < kAcross; ++z)
				for (int x = 0; x < kAcross; ++x)
				{
					const glm::vec3 p(origin.x + x * kCell, y * kCell, origin.z + z * kCell);
					at(x, y, z) = { m_CaveA.At(p.x / 46.0f, p.y / 24.0f, p.z / 46.0f), m_CaveB.At(p.x / 46.0f, p.y / 24.0f, p.z / 46.0f) };
				}

		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int ground = heights[HeightIndex(x, z)];
				// Under water, a roof is kept: nothing drains into the caves.
				const int top = std::min(ground <= kSeaLevel + 2 ? ground - 5 : ground, ranges ? kWorldHeight : 70);
				for (int y = 4; y <= top; ++y)
				{
					const int cx = x / kCell, cy = y / kCell, cz = z / kCell;
					const glm::vec3 f = glm::vec3(x % kCell, y % kCell, z % kCell) / float(kCell);
					const glm::vec2 low = glm::mix(glm::mix(at(cx, cy, cz), at(cx + 1, cy, cz), f.x), glm::mix(at(cx, cy, cz + 1), at(cx + 1, cy, cz + 1), f.x), f.z);
					const glm::vec2 high = glm::mix(glm::mix(at(cx, cy + 1, cz), at(cx + 1, cy + 1, cz), f.x), glm::mix(at(cx, cy + 1, cz + 1), at(cx + 1, cy + 1, cz + 1), f.x), f.z);
					const glm::vec2 v = glm::mix(low, high, f.y);
					const float width = y > ground - 6 ? 0.006f : 0.014f + 0.012f * std::max(0.0f, 1.0f - float(y) / 70.0f);
					if (v.x * v.x + v.y * v.y < width) out.Set(x, y, z, kAir);
				}
			}
	}

	void TerraceGenerator::PlaceVeins(ColumnBuilder& out) const
	{
		const ColumnPos at = out.Position();
		Random dice((std::uint64_t(HashCell(at.X, 1, at.Z, m_Seed)) << 32) | HashCell(at.X, 2, at.Z, m_Seed));
		const auto place = [&](const Vein& vein)
		{
			for (int i = 0; i < vein.Tries; ++i)
			{
				glm::ivec3 p(dice.Range(0, kSectionSize - 1), dice.Range(vein.Lowest, vein.Highest), dice.Range(0, kSectionSize - 1));
				for (int k = 0; k < vein.Size; ++k)
				{
					const BlockId here = out.Get(p.x, p.y, p.z);
					if (here == m_Deep || std::find(m_Beds.begin(), m_Beds.end(), here) != m_Beds.end()) out.Set(p.x, p.y, p.z, vein.Ore, m_Blocks.Get(vein.Ore).MetaIn(m_Blocks.Get(here)));
					p += FaceNormal(dice.Range(0, kFaces - 1));
					p = glm::clamp(p, glm::ivec3(0, 3, 0), glm::ivec3(kSectionMask, kWorldHeight - 1, kSectionMask));
				}
			}
		};
		for (const Vein& vein : m_Veins) place(vein);
		if (Ranges()) for (const Vein& vein : m_HighVeins) place(vein);
	}

	void TerraceGenerator::PlaceGrowths(ColumnBuilder& out, const std::vector<int>& heights) const
	{
		const glm::ivec3 origin = out.Origin();
		// Large things first, then the plants in what is left.
		const std::vector<glm::ivec3> hamlets = HamletsNear(origin);
		const std::vector<Site> sites = SitesNear(origin);
		for (int pass = 0; pass < 2; ++pass)
			for (std::size_t kind = 0; kind < m_Biomes.size(); ++kind)
				for (std::size_t g = 0; g < m_Biomes[kind].Growths.size(); ++g)
				{
					const Biome::Growth& growth = m_Biomes[kind].Growths[g];
					if ((growth.Spacing == 1) != (pass == 1)) continue;
					const int reach = growth.Spacing == 1 ? 0 : Feature::kReach;
					const std::uint32_t salt = m_Seed + std::uint32_t(kind * 31 + g * 7 + 100);
					auto cell = [&](int v) { return v >= 0 ? v / growth.Spacing : -((-v + growth.Spacing - 1) / growth.Spacing); };
					for (int cz = cell(origin.z - reach); cz <= cell(origin.z + kSectionSize - 1 + reach); ++cz)
						for (int cx = cell(origin.x - reach); cx <= cell(origin.x + kSectionSize - 1 + reach); ++cx)
						{
							const std::uint32_t hash = HashCell(cx, 3, cz, salt);
							Random dice(hash);
							if (!dice.Chance(growth.Chance)) continue;
							const int wx = cx * growth.Spacing + dice.Range(0, growth.Spacing - 1), wz = cz * growth.Spacing + dice.Range(0, growth.Spacing - 1);
							if (pass == 0 && std::any_of(hamlets.begin(), hamlets.end(), [&](const glm::ivec3& h) { return std::max(std::abs(h.x - wx), std::abs(h.z - wz)) < Hamlet::kWide; })) continue;
							if (std::any_of(sites.begin(), sites.end(), [&](const Site& site) { return site.Covers(wx, wz, pass == 0 ? Feature::kReach : 0); })) continue;
							const int lx = wx - origin.x, lz = wz - origin.z;
							if (lx < -reach || lz < -reach || lx >= kSectionSize + reach || lz >= kSectionSize + reach) continue;
							const int ground = heights[HeightIndex(lx, lz)];
							if (ground > 104 && !growth.Digs && ground > kTreeLine + int(m_Warp.At(float(wx) / 70.0f, float(wz) / 70.0f) * 14.0f)) continue;
							if (ground <= kSeaLevel + 1 || SlopeAt(heights, lx, lz) > 1 || &BiomeAt(wx, wz) != &m_Biomes[kind]) continue;
							if (growth.Digs && (OverHollow(wx, wz) || OverDungeon(wx, wz, Feature::kReach + 2))) continue;
							const glm::ivec3 foot(wx, ground, wz);
							if (out.Holds(foot) && out.GetWorld(foot) == kAir) continue;   // a cave opens there
							growth.What->Place(out, foot, dice);
						}
				}
	}

	void TerraceGenerator::PlaceHeights(ColumnBuilder& out, const std::vector<int>& heights) const
	{
		const glm::ivec3 origin = out.Origin();
		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int wx = origin.x + x, wz = origin.z + z, ground = heights[HeightIndex(x, z)];
				if (ground <= 104 || SlopeAt(heights, x, z) > 1 || out.Get(x, ground, z) == kAir || out.Get(x, ground + 1, z) != kAir) continue;
				const float warp = m_Warp.Fractal(float(wx) / 70.0f, float(wz) / 70.0f, 2) * 14.0f;
				if (float(ground) <= float(kTreeLine) + warp) continue;
				// In patches; under the snow, only a flower here and there.
				Random dice(HashCell(wx, 43, wz, m_Seed));
				const bool snowy = float(ground) > float(kSnowLine) + warp;
				const float patch = std::max(0.0f, m_Damp.At(float(wx) / 13.0f, float(wz) / 13.0f));
				if (dice.Chance(snowy ? 0.004f : 0.05f * patch)) out.Set(x, ground + 1, z, m_HighFlower);
				else if (!snowy && dice.Chance(0.04f + 0.5f * patch)) out.Set(x, ground + 1, z, m_HighGrass);
			}
	}

	std::optional<Waterfall> TerraceGenerator::FallIn(int squareX, int squareZ) const
	{
		if (!Heights()) return {};
		const auto fall = m_Falls.In(squareX, squareZ, [this](int x, int z) { return GroundHeight(x, z); });
		if (!fall) return {};
		const auto hamlet = NearestHamlet(glm::vec3(fall->Lip));
		return hamlet && std::max(std::abs(hamlet->x - fall->Lip.x), std::abs(hamlet->z - fall->Lip.z)) < Hamlet::kWide + Falls::kAround ? std::nullopt : fall;
	}

	std::optional<Waterfall> TerraceGenerator::NearestFall(const glm::vec3& at, float reach) const
	{
		std::optional<Waterfall> best;
		const int x = int(std::floor(at.x)), z = int(std::floor(at.z)), far = int(reach) + Falls::kAround;
		for (int sz = Falls::Square(z - far); sz <= Falls::Square(z + far); ++sz)
			for (int sx = Falls::Square(x - far); sx <= Falls::Square(x + far); ++sx)
				if (const auto fall = FallIn(sx, sz))
					if (const float away = glm::length(fall->Landing() - at); away < reach) { reach = away; best = fall; }
		return best;
	}

	void TerraceGenerator::PlaceFalls(ColumnBuilder& out) const
	{
		const glm::ivec3 origin = out.Origin();
		constexpr int kFar = Falls::kAround;
		for (int sz = Falls::Square(origin.z - kFar); sz <= Falls::Square(origin.z + kSectionSize - 1 + kFar); ++sz)
			for (int sx = Falls::Square(origin.x - kFar); sx <= Falls::Square(origin.x + kSectionSize - 1 + kFar); ++sx)
				if (const auto fall = FallIn(sx, sz); fall && fall->Lip.x >= origin.x - kFar && fall->Lip.z >= origin.z - kFar && fall->Lip.x < origin.x + kSectionSize + kFar && fall->Lip.z < origin.z + kSectionSize + kFar)
					m_Falls.Place(out, *fall, [this](int x, int z) { return GroundHeight(x, z); });
	}

	void WorldGenerator::Grow(ColumnBuilder& out, const std::vector<Biome>& biomes, std::uint32_t seed, int lowest) const
	{
		const glm::ivec3 origin = out.Origin();
		for (int pass = 0; pass < 2; ++pass)
			for (std::size_t kind = 0; kind < biomes.size(); ++kind)
				for (std::size_t g = 0; g < biomes[kind].Growths.size(); ++g)
				{
					const Biome::Growth& growth = biomes[kind].Growths[g];
					if ((growth.Spacing == 1) != (pass == 1)) continue;
					const int reach = growth.Spacing == 1 ? 0 : Feature::kReach;
					const auto cell = [&](int v) { return int(std::floor(float(v) / float(growth.Spacing))); };
					for (int cz = cell(origin.z - reach); cz <= cell(origin.z + kSectionSize - 1 + reach); ++cz)
						for (int cx = cell(origin.x - reach); cx <= cell(origin.x + kSectionSize - 1 + reach); ++cx)
						{
							Random dice(HashCell(cx, 5, cz, seed + std::uint32_t(kind * 31 + g * 7)));
							if (!dice.Chance(growth.Chance)) continue;
							const int wx = cx * growth.Spacing + dice.Range(0, growth.Spacing - 1), wz = cz * growth.Spacing + dice.Range(0, growth.Spacing - 1);
							const int ground = GroundHeight(wx, wz);
							if (ground < lowest || &BiomeAt(wx, wz) != &biomes[kind]) continue;
							growth.What->Place(out, { wx, ground, wz }, dice);
						}
				}
	}

	std::optional<glm::ivec3> WorldGenerator::HouseOf(const glm::ivec3& hamlet, int house) const
	{
		const glm::ivec2 spot = Hamlet::Spot(house);
		const int x = hamlet.x + spot.x, z = hamlet.z + spot.y, y = GroundHeight(x, z);
		if (y <= kSeaLevel || std::abs(y - hamlet.y) > 5) return {};
		return glm::ivec3(x, y, z);
	}

	std::optional<glm::ivec3> WorldGenerator::NearestHamlet(const glm::vec3& at, glm::ivec2* square) const
	{
		const glm::ivec2 mine(int(std::floor(at.x / float(Hamlet::kSpacing))), int(std::floor(at.z / float(Hamlet::kSpacing))));
		std::optional<glm::ivec3> best;
		float nearest = 1e12f;
		for (int z = -1; z <= 1; ++z)
			for (int x = -1; x <= 1; ++x)
			{
				const auto hamlet = HamletIn(mine.x + x, mine.y + z);
				if (!hamlet) continue;
				const float far = glm::length(glm::vec2(float(hamlet->x) - at.x, float(hamlet->z) - at.z));
				if (far >= nearest) continue;
				nearest = far;
				best = hamlet;
				if (square) *square = mine + glm::ivec2(x, z);
			}
		return best;
	}

	std::optional<glm::ivec3> TerraceGenerator::HamletIn(int squareX, int squareZ) const
	{
		{
			const std::lock_guard lock(m_HamletsLock);
			if (const auto known = m_Hamlets.find({ squareX, squareZ }); known != m_Hamlets.end()) return known->second;
		}
		std::optional<glm::ivec3> found;
		Random dice(HashCell(squareX, 21, squareZ, m_Seed));
		if (dice.Chance(0.85f))
			for (int i = 0; i < 40 && !found; ++i)   // the first dry and rather flat place
			{
				const int x = squareX * Hamlet::kSpacing + dice.Range(30, Hamlet::kSpacing - 30), z = squareZ * Hamlet::kSpacing + dice.Range(30, Hamlet::kSpacing - 30);
				const int y = GroundHeight(x, z);
				if (y <= kSeaLevel + 1 || y > 75) continue;
				int houses = 0;
				for (int house = 0; house < Hamlet::kHouses; ++house) houses += HouseOf({ x, y, z }, house).has_value();
				if (houses >= 5) found = glm::ivec3(x, y, z);
			}
		const std::lock_guard lock(m_HamletsLock);
		return m_Hamlets.emplace(std::pair{ squareX, squareZ }, found).first->second;
	}

	std::optional<Site> WorldGenerator::NearestSite(const glm::vec3& at) const
	{
		const glm::ivec2 mine(int(std::floor(at.x / float(Landmark::kSpacing))), int(std::floor(at.z / float(Landmark::kSpacing))));
		std::optional<Site> best;
		float nearest = 1e12f;
		for (int z = -1; z <= 1; ++z)
			for (int x = -1; x <= 1; ++x)
				if (const auto site = SiteIn(mine.x + x, mine.y + z))
					if (const float far = glm::length(glm::vec2(float(site->Foot.x) - at.x, float(site->Foot.z) - at.z)); far < nearest) { nearest = far; best = site; }
		return best;
	}

	std::optional<Site> TerraceGenerator::SiteIn(int squareX, int squareZ) const
	{
		{
			const std::lock_guard lock(m_SitesLock);
			if (const auto known = m_Sites.find({ squareX, squareZ }); known != m_Sites.end()) return known->second;
		}
		constexpr int kIn = Landmark::kFarthest + 8;   // none crosses into the next square
		constexpr float kLived = 900.0f;               // where people had been before there were any
		std::optional<Site> found;
		Random dice(HashCell(squareX, 31, squareZ, m_Seed));
		const glm::vec3 spawn = SpawnPoint();
		const bool any = dice.Chance(0.8f);
		// In the ranges, first of all a lookout on a summit.
		if (Heights())
			for (int i = 0; i < 4 && !found; ++i)
			{
				const Landmark::Heights ground = [this](int gx, int gz) { return GroundHeight(gx, gz); };
				Random own(HashCell(squareX, 32 + i, squareZ, m_Seed));
				const glm::ivec2 low(squareX * Landmark::kSpacing + kIn, squareZ * Landmark::kSpacing + kIn), high = low + Landmark::kSpacing - 2 * kIn;
				const glm::ivec2 top = m_Lookout->Seek(ground, own.Range(low.x, high.x), own.Range(low.y, high.y));
				if (top.x < low.x || top.y < low.y || top.x > high.x || top.y > high.y) continue;
				if (const auto hamlet = NearestHamlet({ float(top.x), 0.0f, float(top.y) }); hamlet && Site{ m_Lookout.get(), { top.x, 0, top.y }, 0 }.Covers(hamlet->x, hamlet->z, Hamlet::kWide + Feature::kReach)) continue;
				if (const int foot = m_Lookout->Foot(ground, top.x, top.y, 0); foot >= 0) found = Site{ m_Lookout.get(), { top.x, foot, top.y }, 0 };
			}
		for (int i = 0; any && i < 24 && !found; ++i)
		{
			const int x = squareX * Landmark::kSpacing + dice.Range(kIn, Landmark::kSpacing - kIn), z = squareZ * Landmark::kSpacing + dice.Range(kIn, Landmark::kSpacing - kIn);
			const Landmark* what = m_Landmarks[std::size_t(dice.Range(0, int(m_Landmarks.size()) - 1))].get();
			const std::uint32_t seed = dice.Next();
			if (glm::length(glm::vec2(float(x), float(z))) < (m_Edition < 3 ? kLived : 0.0f) || glm::length(glm::vec2(float(x) - spawn.x, float(z) - spawn.z)) < 90.0f) continue;
			if (const auto hamlet = NearestHamlet({ float(x), 0.0f, float(z) }); hamlet && Site{ what, { x, 0, z }, seed }.Covers(hamlet->x, hamlet->z, Hamlet::kWide + Feature::kReach)) continue;
			if (const int foot = what->Foot([this](int gx, int gz) { return GroundHeight(gx, gz); }, x, z, seed); foot >= 0) found = Site{ what, { x, foot, z }, seed };
		}
		const std::lock_guard lock(m_SitesLock);
		return m_Sites.emplace(std::pair{ squareX, squareZ }, found).first->second;
	}

	std::vector<Site> TerraceGenerator::SitesNear(const glm::ivec3& origin) const
	{
		// None goes further than its own square: only those of the squares this column and its border touch.
		constexpr int kAround = Feature::kReach + 1;
		const auto square = [](int v) { return int(std::floor(float(v) / float(Landmark::kSpacing))); };
		std::vector<Site> near;
		for (int z = square(origin.z - kAround); z <= square(origin.z + kSectionSize + kAround); ++z)
			for (int x = square(origin.x - kAround); x <= square(origin.x + kSectionSize + kAround); ++x)
				if (const auto site = SiteIn(x, z); site && site->Covers(std::clamp(site->Foot.x, origin.x, origin.x + kSectionSize - 1), std::clamp(site->Foot.z, origin.z, origin.z + kSectionSize - 1), 2 * Feature::kReach)) near.push_back(*site);
		return near;
	}

	std::vector<glm::ivec3> TerraceGenerator::HamletsNear(const glm::ivec3& origin) const
	{
		constexpr int kFar = Hamlet::kWide + Feature::kReach + 2;
		const auto square = [](int v) { return int(std::floor(float(v) / float(Hamlet::kSpacing))); };
		std::vector<glm::ivec3> near;
		for (int z = square(origin.z - kFar); z <= square(origin.z + kSectionSize + kFar); ++z)
			for (int x = square(origin.x - kFar); x <= square(origin.x + kSectionSize + kFar); ++x)
				if (const auto hamlet = HamletIn(x, z)) near.push_back(*hamlet);
		return near;
	}

	void TerraceGenerator::PlaceHamlets(ColumnBuilder& out) const
	{
		const glm::ivec3 origin = out.Origin();
		const auto touches = [&](const glm::ivec3& foot)
		{
			const int x = foot.x - origin.x, z = foot.z - origin.z;
			return x >= -Feature::kReach && z >= -Feature::kReach && x < kSectionSize + Feature::kReach && z < kSectionSize + Feature::kReach;
		};
		for (const glm::ivec3& hamlet : HamletsNear(origin))
		{
			Random dice(HashCell(hamlet.x, 22, hamlet.z, m_Seed));
			if (touches(hamlet)) m_Commons->Place(out, hamlet, dice);
			for (int house = 0; house < Hamlet::kHouses; ++house)
			{
				const glm::ivec2 spot = Hamlet::Spot(house);
				if (!touches(hamlet + glm::ivec3(spot.x, 0, spot.y))) continue;
				const auto foot = HouseOf(hamlet, house);
				if (!foot) continue;
				const int side = std::abs(spot.x) > std::abs(spot.y) ? (spot.x > 0 ? 1 : 0) : (spot.y > 0 ? 3 : 2);
				Random own(HashCell(foot->x, 23, foot->z, m_Seed));
				m_Houses[std::size_t(side)]->Place(out, *foot, own);
			}
		}
	}

	glm::vec3 TerraceGenerator::SpawnPoint() const
	{
		// The closest dry and flat place around the origin.
		for (int radius = 0; radius < 1200; radius += 8)
			for (int side = 0; side < 8; ++side)
			{
				static const int dx[8] = { 1, 1, 0, -1, -1, -1, 0, 1 }, dz[8] = { 0, 1, 1, 1, 0, -1, -1, -1 };
				const int x = dx[side] * radius, z = dz[side] * radius, y = GroundHeight(x, z);
				if (y > kSeaLevel + 2 && y < 70 && GroundHeight(x + 2, z) == y && GroundHeight(x, z + 2) == y && GroundHeight(x - 2, z - 2) == y) return glm::vec3(float(x) + 0.5f, float(y + 1), float(z) + 0.5f);
			}
		return glm::vec3(0.5f, float(kWorldHeight - 2), 0.5f);
	}
}
