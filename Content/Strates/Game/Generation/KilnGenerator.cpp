#include "KilnGenerator.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/FluidBlock.h>
#include <Game/Render/SectionMesh.h>

namespace Strates
{
	KilnGenerator::KilnGenerator(const BlockRegistry& blocks, std::uint32_t seed)
		: m_Seed(seed), m_Relief(seed + 21), m_Roof(seed + 22), m_Pillars(seed + 23), m_Land(seed + 24),
		m_Blocks(blocks), m_Clay(blocks.Find("terre_cuite")), m_Soot(blocks.Find("suie")), m_Ore(blocks.Find("cobalt")), m_Blown(blocks.Find("verre_souffle")),
		m_Molten(blocks.Find("verre_fondu")), m_Bedrock(blocks.Find("fondement"))
	{
		const BlockId glazed = blocks.Find("emaillee");
		const auto flower = std::make_shared<Tuft>(blocks, "fleur_verre");
		const auto jar = std::make_shared<Tuft>(blocks, "jarre");
		const auto chimneys = std::make_shared<StoneColumns>(blocks, "cheminee", "brasier");
		const auto spire = std::make_shared<Spire>(blocks, "verre_souffle", 5, 11);
		m_Biomes.push_back({ "Clay Steps", m_Clay, m_Clay, { 0.95f, 0.62f, 0.44f }, 1.0f, -0.5f, { { chimneys, 0.45f, 27 }, { jar, 0.45f, 15 }, { flower, 0.012f, 1 } }, Fall::None });
		m_Biomes.push_back({ "Blue Glaze", glazed, m_Clay, { 0.44f, 0.66f, 0.95f }, 1.0f, 0.5f, { { spire, 0.55f, 19 }, { jar, 0.30f, 15 }, { flower, 0.045f, 1 } }, Fall::None });
	}

	const Biome& KilnGenerator::BiomeAt(int x, int z) const { return m_Biomes[m_Land.Fractal(float(x) / 190.0f, float(z) / 190.0f, 2) > 0.04f ? 1 : 0]; }

	KilnGenerator::Room KilnGenerator::RoomAt(int x, int z) const
	{
		const float fx = float(x), fz = float(z);
		// Steps four blocks high, their edges a little worn.
		const float height = 34.0f + 36.0f * m_Relief.Fractal(fx / 120.0f, fz / 120.0f, 3), step = std::floor(height / 4.0f), along = height / 4.0f - step;
		float floor = 4.0f * (step + glm::smoothstep(0.80f, 1.0f, along));
		float roof = 76.0f + 26.0f * m_Roof.Fractal(fx / 70.0f, fz / 70.0f, 3);
		// The pillars widen towards the ground and the roof.
		if (const float pillar = (m_Pillars.Fractal(fx / 42.0f, fz / 42.0f, 2) - 0.26f) / 0.16f; pillar > 0.0f)
		{
			floor += 18.0f * pillar * pillar;
			roof -= 22.0f * pillar * pillar;
		}
		return { std::clamp(int(floor), 16, 80), std::clamp(int(roof), 40, 90) };
	}

	int KilnGenerator::GroundHeight(int x, int z) const
	{
		const Room room = RoomAt(x, z);
		return room.Open() ? room.Floor : -1;
	}

	BlockId KilnGenerator::RockAt(int x, int y, int z, float warp) const
	{
		const std::uint32_t dice = HashCell(x >> 1, y >> 1, z >> 1, m_Seed);   // small pockets
		if (dice % 83 == 0 && (dice >> 8) % 3 == 0) return m_Ore;
		return BedAt(y, warp);
	}

	BlockId KilnGenerator::BedAt(int y, float warp) const
	{
		const int bed = int(std::floor((float(y) + warp * 7.0f) / 3.0f));
		return bed % 4 == 0 || y < 20 ? m_Soot : m_Clay;
	}

	ColumnData KilnGenerator::Generate(ColumnPos at) const
	{
		ColumnBuilder out(at);
		const glm::ivec3 origin = out.Origin();
		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int wx = origin.x + x, wz = origin.z + z;
				const Biome& biome = BiomeAt(wx, wz);
				out.Tint()[std::size_t(x + z * kSectionSize)] = PackColor(biome.PlantColor.r, biome.PlantColor.g, biome.PlantColor.b);
				const Room room = RoomAt(wx, wz);
				const float warp = m_Land.Fractal(float(wx) / 60.0f, float(wz) / 60.0f, 2);
				for (int y = 0; y <= kTop; ++y)
				{
					if (room.Open() && y > room.Floor && y < room.Roof) { if (y <= kGlass) out.Set(x, y, z, m_Molten); continue; }
					BlockId block = RockAt(wx, y, wz, warp);
					if (y == 0 || y == kTop) block = m_Bedrock;
					else if (room.Open() && y == room.Floor) block = y <= kGlass + 1 ? m_Soot : biome.Cover;
					out.Set(x, y, z, block, block == m_Ore ? m_Blocks.Get(m_Ore).MetaIn(m_Blocks.Get(BedAt(y, warp))) : std::uint8_t(0));
				}
			}
		Hang(out);
		Grow(out, m_Biomes, m_Seed, kGlass + 2);
		return out.Finish();
	}

	void KilnGenerator::Hang(ColumnBuilder& out) const
	{
		const glm::ivec3 origin = out.Origin();
		const auto each = [&](int apart, std::uint32_t salt, const auto& what)
		{
			const auto cell = [&](int v) { return int(std::floor(float(v) / float(apart))); };
			for (int cz = cell(origin.z); cz <= cell(origin.z + kSectionSize - 1); ++cz)
				for (int cx = cell(origin.x); cx <= cell(origin.x + kSectionSize - 1); ++cx)
				{
					Random dice(HashCell(cx, int(salt), cz, m_Seed));
					const int wx = cx * apart + dice.Range(0, apart - 1), wz = cz * apart + dice.Range(0, apart - 1);
					const Room room = RoomAt(wx, wz);
					if (out.Holds({ wx, room.Roof, wz }) && room.Roof - room.Floor > 16) what(wx, wz, room, dice);
				}
		};
		// Drops of blown glass, that light the roof.
		each(10, 11, [&](int x, int z, const Room& room, Random& dice)
		{
			if (dice.Chance(0.45f)) for (int i = dice.Range(1, 6); i > 0; --i) out.SetWorld({ x, room.Roof - i, z }, m_Blown);
		});
		// The glass that falls into the sea: only where there is sea all around.
		each(44, 12, [&](int x, int z, const Room& room, Random&)
		{
			for (int side = 0; side < 4; ++side) if (RoomAt(x + (side & 1 ? 5 : -5), z + (side & 2 ? 5 : -5)).Floor >= kGlass) return;
			if (room.Floor >= kGlass) return;
			out.SetWorld({ x, room.Roof, z }, m_Molten);
			for (int y = room.Roof - 1; y > kGlass; --y) out.SetWorld({ x, y, z }, m_Molten, FluidBlock::kFalling);
		});
	}

	glm::vec3 KilnGenerator::SpawnPoint() const { return glm::vec3(0.5f, float(std::max(GroundHeight(0, 0), kGlass) + 1), 0.5f); }
}
