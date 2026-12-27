#include "FoldGenerator.h"

#include <algorithm>
#include <cmath>

#include <Game/Blocks/FluidBlock.h>
#include <Game/Render/SectionMesh.h>

#include "Ruins.h"

namespace Strates
{
	FoldGenerator::FoldGenerator(const BlockRegistry& blocks, std::uint32_t seed)
		: m_Seed(seed), m_Isles(seed + 11), m_Relief(seed + 12), m_Land(seed + 13),
		m_Nacre(blocks.Find("nacre")), m_Deep(blocks.Find("rosepierre")), m_Ore(blocks.Find("aurine")), m_Light(blocks.Find("luminelle")), m_Water(blocks.Find("eau"))
	{
		const BlockId moss = blocks.Find("mue");
		const auto plume = std::make_shared<Tuft>(blocks, "plumeau");
		const auto reed = std::make_shared<LanternReed>(blocks);
		const auto cairn = std::make_shared<Cairn>(blocks, "nacre");
		m_Biomes.push_back({ "Upper Fold", moss, m_Nacre, { 0.80f, 0.70f, 0.95f }, 0.0f, 0.0f, { { cairn, 0.20f, 19 }, { plume, 0.10f, 1 } }, Fall::Spores });
		m_Biomes.push_back({ "Hanging Reedbeds", moss, m_Nacre, { 0.62f, 0.86f, 0.90f }, 0.2f, 0.5f, { { reed, 0.45f, 8 }, { plume, 0.22f, 1 } }, Fall::Spores });
		const auto shrine = std::make_shared<FoldShrine>(blocks);
		for (Biome& biome : m_Biomes) biome.Growths.push_back({ shrine, 0.80f, 67 });
	}

	const Biome& FoldGenerator::BiomeAt(int x, int z) const { return m_Biomes[m_Land.Fractal(float(x) / 240.0f, float(z) / 240.0f, 2) > 0.05f ? 1 : 0]; }

	FoldGenerator::Slice FoldGenerator::SliceAt(int level, int x, int z) const
	{
		const float fx = float(x), fz = float(z), shift = float(level) * 517.0f;
		const float isle = m_Isles.Fractal(fx / 85.0f + shift, fz / 85.0f - shift, 3) - 0.17f - 0.04f * float(level);
		if (isle <= 0.0f) return {};
		// Terraced on top, a hanging belly below.
		const float relief = m_Relief.Fractal(fx / 45.0f + shift, fz / 45.0f, 2);
		const int top = 38 + level * 25 + int(std::floor(relief * 5.0f)) * 2;
		const float belly = std::min(isle * 60.0f, 15.0f) + relief * 2.0f;
		return { top - std::max(1, int(belly)), top };
	}

	int FoldGenerator::GroundHeight(int x, int z) const
	{
		for (int level = kLevels; level-- > 0;)
			if (const Slice slice = SliceAt(level, x, z); slice.Top >= slice.Bottom) return slice.Top;
		return -1;
	}

	ColumnData FoldGenerator::Generate(ColumnPos at) const
	{
		ColumnBuilder out(at);
		const glm::ivec3 origin = out.Origin();
		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int wx = origin.x + x, wz = origin.z + z;
				const Biome& biome = BiomeAt(wx, wz);
				out.Tint()[std::size_t(x + z * kSectionSize)] = PackColor(biome.PlantColor.r, biome.PlantColor.g, biome.PlantColor.b);
				for (int level = 0; level < kLevels; ++level)
				{
					const Slice slice = SliceAt(level, wx, wz);
					for (int y = slice.Bottom; y <= slice.Top; ++y)
					{
						const std::uint32_t dice = HashCell(wx >> 1, y >> 1, wz >> 1, m_Seed);   // small pockets
						BlockId block = (y / 3) % 3 == 1 ? m_Deep : m_Nacre;
						if (dice % 97 == 0) block = m_Ore;
						else if (y <= slice.Bottom + 1 && dice % 31 == 1) block = m_Light;      // lamps under the isles
						out.Set(x, y, z, y == slice.Top ? biome.Cover : block);
					}
				}
			}

		// Springs: the water has gone through the isle and falls to the next one, or for ever.
		constexpr int kApart = 38;
		for (int cz = int(std::floor(float(origin.z) / kApart)) - 1; cz <= (origin.z + kSectionSize) / kApart + 1; ++cz)
			for (int cx = int(std::floor(float(origin.x) / kApart)) - 1; cx <= (origin.x + kSectionSize) / kApart + 1; ++cx)
			{
				Random dice(HashCell(cx, 9, cz, m_Seed));
				const int wx = cx * kApart + dice.Range(0, kApart - 1), wz = cz * kApart + dice.Range(0, kApart - 1);
				int y = GroundHeight(wx, wz);
				if (y < 0 || !dice.Chance(0.7f) || !out.Holds({ wx, y, wz })) continue;
				out.SetWorld({ wx, y, wz }, m_Water);
				bool through = false;   // the belly of the isle
				while (--y >= 0)
				{
					const bool empty = out.GetWorld({ wx, y, wz }) == kAir;
					if (through && !empty) break;
					through |= empty;
					out.SetWorld({ wx, y, wz }, m_Water, FluidBlock::kFalling);
				}
			}

		// What grows, on the highest isle of each place. Large things first.
		for (int pass = 0; pass < 2; ++pass)
			for (std::size_t kind = 0; kind < m_Biomes.size(); ++kind)
				for (std::size_t g = 0; g < m_Biomes[kind].Growths.size(); ++g)
				{
					const Biome::Growth& growth = m_Biomes[kind].Growths[g];
					if ((growth.Spacing == 1) != (pass == 1)) continue;
					const int reach = growth.Spacing == 1 ? 0 : Feature::kReach;
					const auto cell = [&](int v) { return int(std::floor(float(v) / float(growth.Spacing))); };
					for (int cz = cell(origin.z - reach); cz <= cell(origin.z + kSectionSize - 1 + reach); ++cz)
						for (int cx = cell(origin.x - reach); cx <= cell(origin.x + kSectionSize - 1 + reach); ++cx)
						{
							Random dice(HashCell(cx, 5, cz, m_Seed + std::uint32_t(kind * 31 + g * 7)));
							if (!dice.Chance(growth.Chance)) continue;
							const int wx = cx * growth.Spacing + dice.Range(0, growth.Spacing - 1), wz = cz * growth.Spacing + dice.Range(0, growth.Spacing - 1);
							const int ground = GroundHeight(wx, wz);
							if (ground < 0 || &BiomeAt(wx, wz) != &m_Biomes[kind]) continue;
							growth.What->Place(out, { wx, ground, wz }, dice);
						}
				}
		return out.Finish();
	}

	glm::vec3 FoldGenerator::SpawnPoint() const { return glm::vec3(0.5f, float(std::max(GroundHeight(0, 0), 60) + 1), 0.5f); }
}
