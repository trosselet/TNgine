#include "Hollows.h"

#include <algorithm>
#include <cmath>

namespace Strates
{
	using glm::ivec3;

	Hollows::Hollows(const BlockRegistry& blocks, std::uint32_t seed, bool bones)
		: m_Seed(seed), m_Bones(bones), m_Rough(seed + 60), m_Moss(blocks.Find("mousse_creux")), m_Cap(blocks.Find("chapeau")), m_Stem(blocks.Find("chapeau_pied")), m_GreatCap(blocks.Find("grand_chapeau")),
		m_Crystal(blocks.Find("cristal_creux")), m_Water(blocks.Find("eau")), m_Rock(blocks.Find("nuitee")), m_Bedrock(blocks.Find("fondement")),
		m_Dust(blocks.Find("sable_os")), m_Bone(blocks.Find("os_geant")), m_Amber(blocks.Find("ambre_bloc")), m_Cache(blocks.Find("cache")) {}

	std::optional<Hollow> Hollows::In(int squareX, int squareZ, const Heights& ground) const
	{
		Random dice(HashCell(squareX, 61, squareZ, m_Seed));
		if (!dice.Chance(0.75f)) return {};
		Hollow hollow;
		hollow.Wide = 13.0f + 8.0f * dice.Unit();
		hollow.High = 7.0f + 4.0f * dice.Unit();
		constexpr int kIn = kWidest + 1;
		hollow.Middle = { squareX * kSpacing + dice.Range(kIn, kSpacing - 1 - kIn), dice.Range(17, 27), squareZ * kSpacing + dice.Range(kIn, kSpacing - 1 - kIn) };
		hollow.What = dice.Chance(0.55f) ? Hollow::Kind::Caps : Hollow::Kind::Crystals;
		hollow.Seed = dice.Next();
		if (m_Bones && dice.Chance(0.3f)) hollow.What = Hollow::Kind::Bones;   // last: the others stay as they were
		// Deep enough everywhere.
		const int top = hollow.Middle.y + int(hollow.High) + kRoof, side = int(hollow.Wide * 0.6f);
		for (const glm::ivec2 step : { glm::ivec2(0, 0), glm::ivec2(1, 0), glm::ivec2(-1, 0), glm::ivec2(0, 1), glm::ivec2(0, -1) })
			if (ground(hollow.Middle.x + step.x * side, hollow.Middle.z + step.y * side) < top) return {};
		return hollow;
	}

	float Hollows::Depth(const Hollow& hollow, int x, int y, int z) const
	{
		const glm::vec3 gap = glm::vec3(ivec3(x, y, z) - hollow.Middle);
		// The floor has its rises, dry, and its dips, where the pool is.
		const float up = gap.y / (hollow.High * (gap.y > 0.0f ? 1.0f : 0.48f + 0.42f * m_Rough.At(float(x) / 13.0f + 31.7f, float(z) / 13.0f)));
		const float flat = (gap.x * gap.x + gap.z * gap.z) / (hollow.Wide * hollow.Wide);
		return flat + up * up * (gap.y > 0.0f ? 1.0f : std::abs(up)) + 0.28f * m_Rough.At(float(x) / 9.0f, float(y) / 7.0f, float(z) / 9.0f);
	}

	int Hollows::FloorOf(const Hollow& hollow, int x, int z) const
	{
		int y = hollow.Middle.y;
		if (Depth(hollow, x, y, z) >= 1.0f) return -1;
		while (y > 4 && Depth(hollow, x, y, z) < 1.0f) --y;
		return y;
	}

	void Hollows::Carve(ColumnBuilder& out, const Hollow& hollow, const Heights& ground) const
	{
		const ivec3 origin = out.Origin();
		const int low = std::max(4, hollow.Middle.y - int(hollow.High) - 2), high = hollow.Middle.y + int(hollow.High * 1.2f) + 2, pool = PoolOf(hollow);
		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int wx = origin.x + x, wz = origin.z + z, roof = ground(wx, wz) - kRoof;
				for (int y = low; y <= std::min(high, roof); ++y)
				{
					const float depth = Depth(hollow, wx, y, wz);
					if (depth < 1.0f) out.Set(x, y, z, y <= pool ? m_Water : kAir);
					else if (y <= pool && out.Get(x, y, z) == kAir)   // the pool does not drain into the caves
					{
						for (const ivec3 step : { ivec3(1, 0, 0), ivec3(-1, 0, 0), ivec3(0, 0, 1), ivec3(0, 0, -1), ivec3(0, 1, 0) })
							if (y + step.y <= pool && Depth(hollow, wx + step.x, y + step.y, wz + step.z) < 1.0f) { out.Set(x, y, z, m_Rock); break; }
					}
				}
			}
	}

	void Hollows::Dress(ColumnBuilder& out, const Hollow& hollow) const
	{
		const ivec3 origin = out.Origin();
		const bool caps = hollow.What == Hollow::Kind::Caps, bones = hollow.What == Hollow::Kind::Bones;
		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int wx = origin.x + x, wz = origin.z + z, floor = FloorOf(hollow, wx, wz);
				if (floor < 4) continue;
				const std::uint32_t chance = HashCell(wx, 62, wz, hollow.Seed) % 1000u;
				if (const BlockId there = out.Get(x, floor, z); floor > PoolOf(hollow) && there != kAir && there != m_Water && there != m_Bedrock && out.Get(x, floor + 1, z) == kAir)
				{
					if (bones)
					{
						for (int y = 0; y < 3 && floor - y > 3 && out.Get(x, floor - y, z) != kAir && out.Get(x, floor - y, z) != m_Bedrock; ++y) out.Set(x, floor - y, z, m_Dust);
						if (chance < 34) out.Set(x, floor + 1, z, chance < 12 ? m_Bone : m_Amber);
					}
					else if (caps) { out.Set(x, floor, z, m_Moss); if (chance < 150) out.Set(x, floor + 1, z, m_Cap); }
					else if (chance < 60) for (int y = 1; y <= 1 + int(chance % 3u); ++y) out.Set(x, floor + y, z, m_Crystal);
				}
				// What hangs.
				if (chance < (caps ? 970u : 930u)) continue;
				int top = hollow.Middle.y;
				while (top < kWorldHeight - 2 && out.Get(x, top + 1, z) == kAir) ++top;
				if (Depth(hollow, wx, top, wz) >= 1.0f || out.Get(x, top + 1, z) == m_Water) continue;
				for (int y = 0; y < 1 + int(chance % 4u) && top - y > hollow.Middle.y; ++y) out.Set(x, top - y, z, bones ? m_Amber : caps ? m_GreatCap : m_Crystal);
			}
	}

	void Hollows::Grow(ColumnBuilder& out, const Hollow& hollow) const
	{
		constexpr int kGrid = 9, kReach = Feature::kReach;
		const ivec3 origin = out.Origin();
		const auto cell = [](int v) { return int(std::floor(float(v) / float(kGrid))); };
		for (int cz = cell(origin.z - kReach); cz <= cell(origin.z + kSectionSize - 1 + kReach); ++cz)
			for (int cx = cell(origin.x - kReach); cx <= cell(origin.x + kSectionSize - 1 + kReach); ++cx)
			{
				Random dice(HashCell(cx, 63, cz, hollow.Seed));
				if (!dice.Chance(0.6f)) continue;
				const int x = cx * kGrid + dice.Range(0, kGrid - 1), z = cz * kGrid + dice.Range(0, kGrid - 1), floor = FloorOf(hollow, x, z);
				if (floor <= PoolOf(hollow)) continue;
				int room = 0;
				while (room < 14 && Depth(hollow, x, floor + 1 + room, z) < 1.0f) ++room;
				if (room < 5) continue;
				if (hollow.What == Hollow::Kind::Bones && !dice.Chance(0.45f)) continue;
				const auto put = [&](const ivec3& at, BlockId block) { if (Depth(hollow, at.x, at.y, at.z) < 1.0f && out.Holds(at)) out.SetWorld(at, block); };
				if (hollow.What == Hollow::Kind::Caps)
				{
					const int tall = std::min(room - 1, dice.Range(4, 9));
					const float wide = 1.8f + 0.28f * float(tall);
					for (int y = 1; y < tall; ++y) put({ x, floor + y, z }, m_Stem);
					for (int y = 0; y <= 2; ++y)   // a cap that goes down at its rim
					{
						const float radius = y == 0 ? wide : y == 1 ? wide * 0.8f : wide * 0.45f;
						for (int dz = -kReach; dz <= kReach; ++dz) for (int dx = -kReach; dx <= kReach; ++dx)
							if (const float far = glm::length(glm::vec2(float(dx), float(dz))); far <= radius && (y > 0 || far > radius - 1.3f)) put({ x + dx, floor + tall - 1 + y, z + dz }, m_GreatCap);
					}
				}
				else if (hollow.What == Hollow::Kind::Bones)   // a lump of amber, rounded
				{
					const float wide = 1.2f + 0.9f * dice.Unit(), high = 1.2f + 1.6f * dice.Unit();
					for (int dy = 0; dy <= 3; ++dy) for (int dz = -2; dz <= 2; ++dz) for (int dx = -2; dx <= 2; ++dx)
						if (glm::length(glm::vec3(float(dx) / wide, float(dy) / high, float(dz) / wide)) <= 1.0f) put({ x + dx, floor + 1 + dy, z + dz }, m_Amber);
				}
				else   // a bunch of points that part from one foot
				{
					for (int point = dice.Range(2, 4); point > 0; --point)
					{
						const glm::vec2 lean = glm::vec2(dice.Unit() - 0.5f, dice.Unit() - 0.5f) * 1.1f;
						const int tall = std::min(room - 1, dice.Range(3, 8));
						for (int y = 0; y <= tall; ++y)
						{
							const float radius = 0.5f + 0.9f * (1.0f - float(y) / float(tall));
							const glm::vec2 middle = lean * float(y);
							for (int dz = -kReach; dz <= kReach; ++dz) for (int dx = -kReach; dx <= kReach; ++dx)
								if (glm::length(glm::vec2(float(dx), float(dz)) - middle) < radius) put({ x + dx, floor + 1 + y, z + dz }, m_Crystal);
						}
					}
				}
			}
	}

	void Hollows::Lay(ColumnBuilder& out, const Hollow& hollow) const
	{
		const int floor = FloorOf(hollow, hollow.Middle.x, hollow.Middle.z);
		if (floor < 4) return;
		const bool turned = hollow.Seed & 1u;
		const int half = int(hollow.Wide * 0.5f), tall = std::min(8, hollow.Middle.y + int(hollow.High * 0.8f) - floor - 1);
		// Along its back, aside from it, and up from the floor in the middle.
		const auto put = [&](int along, int aside, int up, BlockId block, bool always = false)
		{
			const ivec3 at(hollow.Middle.x + (turned ? aside : along - 3), floor + up, hollow.Middle.z + (turned ? along - 3 : aside));
			if (up <= 0 && Depth(hollow, at.x, at.y, at.z) >= 1.0f) return false;
			if ((always || Depth(hollow, at.x, at.y, at.z) < 1.0f) && out.Holds(at)) out.SetWorld(at, block);
			return true;
		};
		for (int along = -half; along <= half; ++along)
		{
			const float share = float(along) / float(half + 1), thin = std::sqrt(1.0f - share * share);
			const int back = std::max(1, int(std::lround(float(tall) * thin)));
			put(along, 0, back, m_Bone);
			put(along, 0, back - 1, m_Bone);   // no gap where it bends
			if ((along + half) % 3 != 1) continue;
			put(along, 0, back + 1, m_Bone);
			// A pair of ribs, down to the ground.
			const int wide = std::max(2, int(std::lround(6.0f * thin)));
			const auto rib = [&](int aside) { const float s = float(aside) / float(wide); return int(std::lround(float(back) * std::sqrt(std::max(0.0f, 1.0f - s * s)))); };
			for (const int side : { -1, 1 }) for (int aside = 1; aside <= wide; ++aside)
			{
				const int top = std::max(1, rib(aside)), low = aside == wide ? -8 : std::min(top, rib(aside + 1) + 1);
				for (int up = top; up >= low && put(along, side * aside, up, m_Bone); --up) {}
			}
		}
		// Its head, on the ground in front of it, with something kept in it.
		for (int along = 0; along < 6; ++along) for (int aside = -2; aside <= 2; ++aside) for (int up = -3; up <= 4; ++up)
		{
			const bool rim = std::abs(aside) == 2 || up <= 0 || up == 4 || along == 0;
			const bool snout = along >= 4 && (up > 2 || std::abs(aside) == 2), corner = std::abs(aside) == 2 && up == 4;
			const bool eye = along == 3 && std::abs(aside) == 2 && (up == 2 || up == 3), mouth = along == 5 && up >= 1 && up <= 2;
			if (snout || corner) continue;
			put(half + 1 + along, aside, up, eye || mouth ? kAir : rim || (along >= 4 && up == 2) ? m_Bone : up == 1 && along == 1 && aside == 0 ? m_Cache : kAir, up > 0);   // whole, even where the wall took it
		}
	}

	void Hollows::Place(ColumnBuilder& out, const Heights& ground, const std::function<bool(int x, int z)>& opens) const
	{
		const ivec3 origin = out.Origin();
		for (int sz = Square(origin.z); sz <= Square(origin.z + kSectionSize - 1); ++sz)
			for (int sx = Square(origin.x); sx <= Square(origin.x + kSectionSize - 1); ++sx)
			{
				const auto hollow = In(sx, sz, ground);
				if (!hollow || !opens(hollow->Middle.x, hollow->Middle.z)) continue;
				const ivec3 near = glm::clamp(hollow->Middle, origin, origin + ivec3(kSectionSize - 1, kWorldHeight, kSectionSize - 1));
				if (glm::length(glm::vec2(float(near.x - hollow->Middle.x), float(near.z - hollow->Middle.z))) > float(kWidest + 4)) continue;
				Carve(out, *hollow, ground);
				Dress(out, *hollow);
				Grow(out, *hollow);
				if (hollow->What == Hollow::Kind::Bones) Lay(out, *hollow);
			}
	}
}
