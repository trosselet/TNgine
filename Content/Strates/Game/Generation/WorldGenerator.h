#pragma once

#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <vector>

#include "Dungeons.h"
#include "Falls.h"
#include "Feature.h"
#include "Hamlet.h"
#include "Hollows.h"
#include "Landmarks.h"
#include "SeaBed.h"

namespace Strates
{
	// What the sky of a country lets fall.
	enum class Fall : std::uint8_t { Rain, Dust, Rime, Spores, None };

	// A kind of country: its ground, its colour and what grows there.
	struct Biome
	{
		struct Growth
		{
			std::shared_ptr<const Feature> What;
			float Chance = 0.0f;   // per cell of its grid
			int Spacing = 1;       // size of that grid: one at most in each
			bool Digs = false;     // goes deep: never over a great room
		};

		std::string Name;
		BlockId Cover = kAir, Soil = kAir;
		glm::vec3 PlantColor{ 1.0f };
		float Heat = 0.0f, Damp = 0.0f;   // the climate it is found in, -1..1
		std::vector<Growth> Growths;
		Fall Weather = Fall::Rain;
		BlockId Beach = kAir;      // by the water; none: coral sand
		bool Frozen = false;       // ice over the water
	};

	// Makes the columns of a dimension. Called from several threads at once: constant.
	class WorldGenerator
	{
	public:
		virtual ~WorldGenerator() = default;
		virtual ColumnData Generate(ColumnPos at) const = 0;
		// Where a new player stands (world coordinates of the feet).
		virtual glm::vec3 SpawnPoint() const = 0;
		virtual int GroundHeight(int x, int z) const = 0;   // the highest cell of the ground; under 0: none
		virtual const Biome& BiomeAt(int x, int z) const = 0;
		// The middle of the hamlet of a square (Hamlet::kSpacing), on the ground, if there is one.
		virtual std::optional<glm::ivec3> HamletIn(int, int) const { return {}; }
		// The great ruin of a square (Landmark::kSpacing), if there is one.
		virtual std::optional<Site> SiteIn(int, int) const { return {}; }
		// The nearest one of the nine squares around.
		std::optional<Site> NearestSite(const glm::vec3& at) const;
		// The waterfall whose foot is the nearest, within that many blocks.
		virtual std::optional<Waterfall> NearestFall(const glm::vec3& /*at*/, float /*reach*/) const { return {}; }
		// Its houses, on the ground: none where the land does not allow it.
		std::optional<glm::ivec3> HouseOf(const glm::ivec3& hamlet, int house) const;
		// The nearest hamlet of the nine squares around, and its square.
		std::optional<glm::ivec3> NearestHamlet(const glm::vec3& at, glm::ivec2* square = nullptr) const;

	protected:
		// What grows in each country, on its ground from `lowest` up. Large things first.
		void Grow(ColumnBuilder& out, const std::vector<Biome>& biomes, std::uint32_t seed, int lowest) const;
	};

	// The first dimension: terraces of coloured rock, laid in beds that show on every cliff.
	class TerraceGenerator final : public WorldGenerator
	{
	public:
		// `edition`: how the land was when a world was made. In the first one, the far countries are only
		// found a long way from the start, where nobody had been yet.
		static constexpr int kEdition = 9;   // 3: great ruins, 4: life on the sea bed, 5: great rooms under the ground, 6: dungeons, 7: ranges and gorges, 8: falls, plants and lookouts in the ranges, 9: great bones under the ground; older worlds only have them far away
		TerraceGenerator(const BlockRegistry& blocks, std::uint32_t seed, int edition = kEdition);
		ColumnData Generate(ColumnPos at) const override;
		glm::vec3 SpawnPoint() const override;

		int GroundHeight(int x, int z) const override;   // before the caves
		const Biome& BiomeAt(int x, int z) const override;
		std::optional<glm::ivec3> HamletIn(int squareX, int squareZ) const override;
		std::optional<Site> SiteIn(int squareX, int squareZ) const override;
		// The dungeon of a square (Dungeons::kSpacing), if there is one.
		std::optional<Dungeon> DungeonIn(int squareX, int squareZ) const;
		// The great room of a square (Hollows::kSpacing), if there is one.
		std::optional<Hollow> HollowIn(int squareX, int squareZ) const;

		// The waterfall of a square (Falls::kSpacing), if there is one.
		std::optional<Waterfall> NearestFall(const glm::vec3& at, float reach) const override;
		std::optional<Waterfall> FallIn(int squareX, int squareZ) const;

		// Over this no tree grows, and over that it is always snow; a little more or less from place to place.
		static constexpr int kTreeLine = 108, kSnowLine = 122;

	private:
		struct Climate { float Heat, Damp; std::size_t Countries; };   // how many of m_Biomes there can be there
		Climate ClimateAt(int x, int z) const;
		bool Heights() const { return m_Edition >= 8; }  // what lives and stands up there, and its falls
		bool Ranges() const { return m_Edition >= 7; }   // its mountains, tables and gorges
		glm::vec3 PlantColorAt(int x, int z) const;
		BlockId RockAt(int x, int y, int z, float warp) const;
		void CarveCaves(ColumnBuilder& out, const std::vector<int>& heights) const;
		bool OverDungeon(int x, int z, int margin) const;
		bool OverHollow(int x, int z) const;   // what is dug from there would come out in a great room
		bool OpensAt(int x, int z) const;   // whether a great room can be there
		void PlaceVeins(ColumnBuilder& out) const;
		void PlaceGrowths(ColumnBuilder& out, const std::vector<int>& heights) const;
		void PlaceHeights(ColumnBuilder& out, const std::vector<int>& heights) const;   // what grows over the trees
		void PlaceFalls(ColumnBuilder& out) const;
		void PlaceHamlets(ColumnBuilder& out) const;
		std::vector<Site> SitesNear(const glm::ivec3& origin) const;
		std::vector<glm::ivec3> HamletsNear(const glm::ivec3& origin) const;

		std::uint32_t m_Seed;
		int m_Edition;
		Noise m_Land, m_Hills, m_Terraces, m_Warp, m_Heat, m_Damp, m_CaveA, m_CaveB, m_Range, m_Peaks, m_Gorge;
		std::vector<Biome> m_Biomes;
		BlockId m_Bedrock, m_Deep, m_Water, m_Sand, m_Ice, m_Snow, m_HighFlower, m_HighGrass;
		std::vector<BlockId> m_Beds;
		struct Vein { BlockId Ore; int Lowest, Highest, Tries, Size; };
		const BlockRegistry& m_Blocks;
		std::vector<Vein> m_Veins, m_HighVeins;   // the second ones: in the ranges too
		SeaBed m_SeaBed;
		Hollows m_Hollows;
		Dungeons m_Dungeons;
		Falls m_Falls;
		std::unique_ptr<Feature> m_Commons;
		std::array<std::unique_ptr<Feature>, 4> m_Houses;   // by the side of the door
		std::vector<std::unique_ptr<Landmark>> m_Landmarks;
		std::unique_ptr<Landmark> m_Lookout;
		mutable std::mutex m_SitesLock;
		mutable std::map<std::pair<int, int>, std::optional<Site>> m_Sites;
		mutable std::mutex m_HamletsLock;                    // asked from every thread
		mutable std::map<std::pair<int, int>, std::optional<glm::ivec3>> m_Hamlets;
	};
}
