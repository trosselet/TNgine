#include "Landmarks.h"

#include <algorithm>
#include <cstdlib>

namespace Strates
{
	using glm::ivec2, glm::ivec3;

	namespace
	{
		// The part of a rectangle that is in the column: large things are gone through once for each.
		struct Span { int X0, X1, Z0, Z1; };
		Span Within(const ColumnBuilder& out, const ivec3& foot, int x0, int x1, int z0, int z1)
		{
			const ivec3 origin = out.Origin() - foot;
			return { std::max(x0, origin.x), std::min(x1, origin.x + kSectionSize - 1), std::max(z0, origin.z), std::min(z1, origin.z + kSectionSize - 1) };
		}

		// The same chance for a cell whichever column asks.
		bool Lucky(const ivec3& at, std::uint32_t seed, int percent) { return int(HashCell(at.x, at.y, at.z, seed) % 100u) < percent; }

		// A pit in steps of three, down which a great stair goes; rooms open on its third step.
		class OldQuarry final : public Landmark
		{
		public:
			explicit OldQuarry(const BlockRegistry& blocks) : m_Edge(blocks.Find("appareil")), m_Floor(blocks.Find("schiste")), m_Stair(blocks.Find("escalier_appareil")), m_Lamp(blocks.Find("bulbe")), m_Glow(blocks.Find("luminelle")),
				m_Inlay(blocks.Find("marqueterie")), m_Post(blocks.Find("lamellier")), m_Cache(blocks.Find("cache")), m_Guarded(blocks.Find("reliquaire")), m_Ores{ blocks.Find("ferrane"), blocks.Find("braisite"), blocks.Find("verdine") } {}
			const char* Name() const override { return "Old Quarry"; }
			ivec2 Reach(std::uint32_t) const override { return ivec2(kHalf + 1); }

			int Foot(const Heights& ground, int x, int z, std::uint32_t) const override
			{
				const int here = ground(x, z);
				if (here < kSeaLevel + 4 || here > 80) return -1;
				for (int dz = -26; dz <= 26; dz += 13)
					for (int dx = -26; dx <= 26; dx += 13)
						if (const int there = ground(x + dx, z + dz); there < kSeaLevel + 3 || std::abs(there - here) > 7) return -1;
				return here;
			}

			void Place(ColumnBuilder& out, const ivec3& foot, const Heights&, std::uint32_t seed) const override
			{
				const Span span = Within(out, foot, -kHalf - 1, kHalf + 1, -kHalf - 1, kHalf + 1);
				for (int z = span.Z0; z <= span.Z1; ++z)
					for (int x = span.X0; x <= span.X1; ++x)
					{
						const int far = std::max(std::abs(x), std::abs(z)), step = std::clamp((kHalf - far) / 3, 0, kSteps), floor = -3 * step;
						if (far > kHalf)   // the rim
						{
							out.SetWorld(foot + ivec3(x, 0, z), m_Edge);
							for (int y = 1; y <= 12; ++y) out.SetWorld(foot + ivec3(x, y, z), kAir);
							continue;
						}
						for (int y = floor + 1; y <= 12; ++y) out.SetWorld(foot + ivec3(x, y, z), kAir);
						const bool edge = far > 2 && (kHalf - far) % 3 == 2;
						for (int y = floor - 2; y <= floor; ++y)
						{
							const ivec3 at = foot + ivec3(x, y, z);
							BlockId block = edge && y == floor ? m_Edge : m_Floor;
							if (far <= 2) block = m_Inlay;
							else if (y < floor && Lucky(at, seed, 7)) block = m_Ores[HashCell(at.x, at.y, at.z, seed + 1) % 3u];
							out.SetWorld(at, block);
						}
						// The great stair, on the side where the sun rises.
						if (x > 2 && std::abs(z) <= 1)
						{
							const int down = kHalf - x + 1;   // one lower at each step
							if (down <= 3 * kSteps)
							{
								out.SetWorld(foot + ivec3(x, 1 - down, z), m_Stair, 0);
								for (int y = -down; y >= floor; --y) out.SetWorld(foot + ivec3(x, y, z), m_Edge);
							}
						}
						else if (edge && step < kSteps && (std::abs(x) == far) && std::abs(z) == far) out.SetWorld(foot + ivec3(x, floor + 1, z), m_Lamp);
					}
				// Rooms, behind the three other walls.
				static const ivec2 ways[3] = { { -1, 0 }, { 0, 1 }, { 0, -1 } };
				constexpr int kLevel = 3, kWall = kHalf - 3 * kLevel + 1;   // the first cell behind the wall
				for (int room = 0; room < 3; ++room)
				{
					const ivec2 way = ways[room], side(way.y, way.x);
					const ivec3 floor = foot + ivec3(0, -3 * kLevel, 0);
					for (int deep = 0; deep <= 7; ++deep)
						for (int across = -3; across <= 3; ++across)
							for (int y = 0; y <= 3; ++y)
							{
								const ivec2 at = way * (kWall + deep) + side * across;
								const bool wall = deep == 7 || std::abs(across) == 3 || y == 0 || (deep == 0 && std::abs(across) > 1);
								if (y == 3 && deep < 3) continue;   // the step above is its ceiling
								out.SetWorld(floor + ivec3(at.x, y, at.y), wall || y == 3 ? m_Edge : kAir);
							}
					const auto put = [&](int deep, int across, BlockId block) { const ivec2 at = way * (kWall + deep) + side * across; out.SetWorld(floor + ivec3(at.x, 1, at.y), block); };
					put(6, 0, m_Cache);
					put(6, 2, m_Glow);
					put(6, -2, m_Glow);
				}
				for (const int x : { -2, 2 }) for (const int z : { -2, 2 }) out.SetWorld(foot + ivec3(x, -3 * kSteps + 1, z), m_Lamp);
				out.SetWorld(foot + ivec3(0, -3 * kSteps + 1, 0), m_Guarded);
				// What lifted the stones: a mast on the rim, and its arm over the pit.
				for (int y = 0; y <= 11; ++y) out.SetWorld(foot + ivec3(-kHalf - 1, y, 6), m_Post);
				for (int x = -kHalf - 3; x <= -kHalf + 9; ++x) if (x >= -kHalf - 1) out.SetWorld(foot + ivec3(x, 11, 6), m_Post);
				for (int y = 8; y <= 10; ++y) out.SetWorld(foot + ivec3(-kHalf + 8, y, 6), m_Post);
			}

		private:
			static constexpr int kHalf = 20, kSteps = 6;
			BlockId m_Edge, m_Floor, m_Stair, m_Lamp, m_Glow, m_Inlay, m_Post, m_Cache, m_Guarded;
			BlockId m_Ores[3];
		};

		// A wall, a tower at each corner, and a hall of two floors in the middle.
		class OldKeep final : public Landmark
		{
		public:
			explicit OldKeep(const BlockRegistry& blocks) : m_Wall(blocks.Find("appareil")), m_Dark(blocks.Find("nuitee")), m_Floor(blocks.Find("planches")), m_Inlay(blocks.Find("marqueterie")), m_Glass(blocks.Find("vitrail")), m_Ladder(blocks.Find("echelle")),
				m_Lamp(blocks.Find("bulbe")), m_Low(blocks.Find("muret")), m_Books(blocks.Find("bibliotheque")), m_Cache(blocks.Find("cache")), m_Guarded(blocks.Find("reliquaire")), m_Moss(blocks.Find("tapis")) {}
			const char* Name() const override { return "Old Keep"; }
			ivec2 Reach(std::uint32_t) const override { return ivec2(kHalf + 3); }

			int Foot(const Heights& ground, int x, int z, std::uint32_t) const override
			{
				int lowest = 1000, highest = 0;
				for (int dz = -16; dz <= 16; dz += 8)
					for (int dx = -16; dx <= 16; dx += 8) { const int there = ground(x + dx, z + dz); lowest = std::min(lowest, there); highest = std::max(highest, there); }
				return lowest > kSeaLevel + 1 && highest - lowest <= 7 && highest < 84 ? highest : -1;
			}

			void Place(ColumnBuilder& out, const ivec3& foot, const Heights& ground, std::uint32_t seed) const override
			{
				constexpr int kAll = kHalf + 3;
				const Span span = Within(out, foot, -kAll, kAll, -kAll, kAll);
				for (int z = span.Z0; z <= span.Z1; ++z)
					for (int x = span.X0; x <= span.X1; ++x)
					{
						const int ax = std::abs(x), az = std::abs(z), far = std::max(ax, az);
						// Distance to the middle of the nearest tower; the towers are round.
						const int tx = ax - kHalf, tz = az - kHalf, round = tx * tx + tz * tz;
						const bool tower = round <= 10, inside = round <= 4;
						if (far > kHalf && !tower) continue;
						const auto set = [&](int y, BlockId block, int meta = 0) { out.SetWorld(foot + ivec3(x, y, z), block, std::uint8_t(meta)); };
						for (int y = 1; y <= 20; ++y) set(y, kAir);
						for (int y = std::min(-3, ground(foot.x + x, foot.z + z) - foot.y - 1); y <= 0; ++y) set(y, m_Wall);   // down to the ground
						const bool gate = z > 0 && ax <= 1;
						if (tower)
						{
							const int high = 13;
							for (int y = 1; y <= high + 1; ++y)
							{
								if (inside) { if (y == high) set(y, m_Floor); }
								else if (y <= high || (x + z) % 2 == 0) set(y, (y == 6 || y == 10) && (tx == 0 || tz == 0) ? m_Glass : m_Wall);
							}
							// In from the yard; up a ladder on the outer wall.
							if ((tx == -2 && tz == -2) || (tx == -1 && tz == -2) || (tx == -2 && tz == -1)) for (int y = 1; y <= 2; ++y) set(y, kAir);
							if (inside && tx == 2 && tz == 0) { set(high, kAir); for (int y = 1; y <= high; ++y) set(y, m_Ladder, x > 0 ? 0 : 1); }
							if (inside && round == 0 && Lucky(foot + ivec3(x, 0, z), seed, 60)) set(high + 1, m_Cache);
							continue;
						}
						if (far == kHalf)   // the wall, worn at the top
						{
							const int high = Lucky(foot + ivec3(x, 1, z), seed, 25) ? 5 : 7;
							if (!(gate && z == kHalf)) for (int y = 1; y <= high; ++y) set(y, m_Wall);
							else for (int y = 4; y <= 7; ++y) set(y, m_Wall);
							if (high == 7) set(8, (x + z) % 2 == 0 ? m_Wall : kAir);
							continue;
						}
						if (far == kHalf - 1 && !(gate && z > 0)) set(5, m_Floor);   // the walk along it
						if (far > kHall) { set(0, gate || far == kHall + 1 ? m_Inlay : m_Moss); if (far == kHalf - 4 && ax == az) { set(1, m_Low); set(2, m_Lamp); } continue; }
						// The hall.
						const bool wall = far == kHall, corner = ax == kHall && az == kHall;
						set(0, (x + z) % 2 == 0 ? m_Inlay : m_Dark);
						for (int y = 1; y <= 11; ++y)
						{
							if (wall) set(y, (y % 5 == 2 || y % 5 == 3) && !corner && (x + z + 40) % 3 == 0 ? m_Glass : corner ? m_Dark : m_Wall);
							else if (y == 5) set(y, m_Floor);
							else if (y == 11) set(y, Lucky(foot + ivec3(x, 11, z), seed, 80) ? m_Wall : kAir);   // the roof has holes
						}
						if (wall && gate) for (int y = 1; y <= 3; ++y) set(y, kAir);
						if (x == kHall - 1 && z == 0) for (int y = 1; y <= 5; ++y) set(y, m_Ladder, 0);
						if (z == -kHall + 1 && ax >= 2 && ax < kHall - 1) for (int y = 6; y <= 7; ++y) set(y, m_Books);
						if (ax == kHall - 2 && az == kHall - 2) { set(1, m_Lamp); set(6, m_Lamp); }
						if (x == 0 && z == -2) set(1, m_Guarded);
						if (z == -kHall + 1 && x == 0) set(6, m_Cache);
					}
			}

		private:
			static constexpr int kHalf = 15, kHall = 7;
			BlockId m_Wall, m_Dark, m_Floor, m_Inlay, m_Glass, m_Ladder, m_Lamp, m_Low, m_Books, m_Cache, m_Guarded, m_Moss;
		};

		// A road in the air on arches, a hundred blocks long. Its rails still hold.
		class Viaduct final : public Landmark
		{
		public:
			explicit Viaduct(const BlockRegistry& blocks) : m_Wall(blocks.Find("appareil")), m_Stone(blocks.Find("ocrelle")), m_Low(blocks.Find("muret")), m_Lamp(blocks.Find("bulbe")), m_Rail(blocks.Find("rail")), m_Power(blocks.Find("rail_vif")),
				m_Ladder(blocks.Find("echelle")), m_Cache(blocks.Find("cache")) {}
			const char* Name() const override { return "Viaduct"; }
			ivec2 Reach(std::uint32_t seed) const override { return seed & 1 ? ivec2(3, kHalf) : ivec2(kHalf, 3); }

			int Foot(const Heights& ground, int x, int z, std::uint32_t seed) const override
			{
				int highest = kSeaLevel, lowest = 1000;
				for (int k = -kHalf; k <= kHalf; k += 6) { const int there = seed & 1 ? ground(x, z + k) : ground(x + k, z); highest = std::max(highest, there); lowest = std::min(lowest, there); }
				// Over a valley or an arm of the sea; the ends can be reached.
				return highest < 80 && highest - lowest >= 7 ? highest + 5 : -1;
			}

			void Place(ColumnBuilder& out, const ivec3& foot, const Heights& ground, std::uint32_t seed) const override
			{
				const bool alongZ = seed & 1;
				const ivec2 reach = Reach(seed);
				const Span span = Within(out, foot, -reach.x, reach.x, -reach.y, reach.y);
				for (int z = span.Z0; z <= span.Z1; ++z)
					for (int x = span.X0; x <= span.X1; ++x)
					{
						const int along = alongZ ? z : x, side = std::abs(alongZ ? x : z), signedSide = alongZ ? x : z;
						const auto set = [&](int y, BlockId block, int meta = 0) { out.SetWorld(foot + ivec3(x, y, z), block, std::uint8_t(meta)); };
						// Pillars every twelve; between them, an arch.
						const int from = ((along + kHalf) % 12 + 12) % 12, near = std::min(from, 12 - from);   // 0: the middle of a pillar
						const bool pillar = near <= 1;
						const int bottom = ground(foot.x + x, foot.z + z) - foot.y;
						if (side <= 2)
						{
							static const int arch[7] = { 0, 0, 5, 3, 2, 1, 1 };
							for (int y = pillar ? std::min(bottom - 1, -1) : -arch[near]; y <= 0; ++y) set(y, y == 0 || near == 0 ? m_Wall : m_Stone);
							for (int y = 1; y <= 5; ++y) set(y, kAir);
							if (side == 2) set(1, m_Low, alongZ ? 12 : 3);
							if (side == 2 && near == 0) set(2, m_Lamp);
							const int way = along == -kHalf ? 1 : along == kHalf ? 2 : 3;
							if (side == 0) set(1, (along + kHalf) % 8 == 4 ? m_Power : m_Rail, alongZ ? way << 2 : way);
							if (side == 1 && signedSide > 0 && std::abs(along) == kHalf) set(1, m_Cache);
						}
						// At each end, a ladder up its side.
						if (signedSide == 3 && std::abs(along) == kHalf) for (int y = bottom + 1; y <= 0; ++y) set(y, m_Ladder, alongZ ? 1 : 3);
						if (signedSide == 2 && std::abs(along) == kHalf) { for (int y = std::min(bottom - 1, -1); y <= 0; ++y) set(y, m_Wall); set(1, kAir); set(2, kAir); }
					}
			}

		private:
			static constexpr int kHalf = 48;
			BlockId m_Wall, m_Stone, m_Low, m_Lamp, m_Rail, m_Power, m_Ladder, m_Cache;
		};

		// On a summit: a round floor open to the wind, a lens to see the land from, a Travel Stone to come
		// back, and a guarded chest for those who climbed.
		class Lookout final : public Landmark
		{
		public:
			explicit Lookout(const BlockRegistry& blocks) : m_Wall(blocks.Find("appareil")), m_Inlay(blocks.Find("marqueterie")), m_Low(blocks.Find("muret")), m_Lamp(blocks.Find("bulbe")), m_Lens(blocks.Find("longue_vue")),
				m_Way(blocks.Find("borne")), m_Guarded(blocks.Find("reliquaire")), m_Cache(blocks.Find("cache")) {}
			const char* Name() const override { return "Lookout"; }
			ivec2 Reach(std::uint32_t) const override { return ivec2(kHalf + 1); }

			ivec2 Seek(const Heights& ground, int x, int z) const override
			{
				ivec2 at(x, z);
				int height = ground(x, z);
				for (int stride = 24; stride >= 2; stride /= 2)
					for (bool higher = true; higher;)
					{
						higher = false;
						for (int face = 0; face < 8; ++face)
						{
							static const ivec2 around[8] = { { 1, 0 }, { 0, 1 }, { -1, 0 }, { 0, -1 }, { 1, 1 }, { -1, 1 }, { -1, -1 }, { 1, -1 } };
							const ivec2 next = at + around[face] * stride;
							if (const int there = ground(next.x, next.y); there > height) { at = next; height = there; higher = true; }
						}
					}
				return at;
			}

			int Foot(const Heights& ground, int x, int z, std::uint32_t) const override
			{
				const int here = ground(x, z);
				return here >= kHigh && here < kWorldHeight - 16 ? here : -1;
			}

			void Place(ColumnBuilder& out, const ivec3& foot, const Heights& ground, std::uint32_t) const override
			{
				const Span span = Within(out, foot, -kHalf, kHalf, -kHalf, kHalf);
				for (int z = span.Z0; z <= span.Z1; ++z)
					for (int x = span.X0; x <= span.X1; ++x)
					{
						const int far = x * x + z * z, ax = std::abs(x), az = std::abs(z);
						if (far > kHalf * kHalf + 2) continue;
						const auto set = [&](int y, BlockId block, int meta = 0) { out.SetWorld(foot + ivec3(x, y, z), block, std::uint8_t(meta)); };
						for (int y = std::clamp(ground(foot.x + x, foot.z + z) - foot.y, -24, 0) - 1; y <= 0; ++y) set(y, m_Wall);
						for (int y = 1; y <= 7; ++y) set(y, kAir);
						if (far <= 5) set(0, m_Inlay);
						const bool rim = far > (kHalf - 1) * (kHalf - 1) + 2;
						if (ax == 4 && az == 4)   // four posts that carry a ring
						{
							for (int y = 1; y <= 5; ++y) set(y, m_Wall);
							set(6, m_Lamp);
						}
						else if (rim && ax > 1 && az > 1) set(1, m_Low, 15);
						if ((ax == 4 && az < 4) || (az == 4 && ax < 4)) set(5, m_Wall);
						// Steps on the four sides, where the wall is open: the ground can be lower.
					}
				const auto put = [&](const ivec3& at, BlockId block) { if (out.Holds(foot + at)) out.SetWorld(foot + at, block); };
				put({ 0, 1, 0 }, m_Lens);
				put({ 3, 1, 3 }, m_Way);
				put({ -3, 1, -3 }, m_Guarded);
				put({ 3, 1, -3 }, m_Cache);
			}

		private:
			static constexpr int kHalf = 6, kHigh = 146;
			BlockId m_Wall, m_Inlay, m_Low, m_Lamp, m_Lens, m_Way, m_Guarded, m_Cache;
		};
	}

	std::unique_ptr<Landmark> MakeLookout(const BlockRegistry& blocks) { return std::make_unique<Lookout>(blocks); }

	std::vector<std::unique_ptr<Landmark>> MakeLandmarks(const BlockRegistry& blocks)
	{
		std::vector<std::unique_ptr<Landmark>> all;
		all.push_back(std::make_unique<OldQuarry>(blocks));
		all.push_back(std::make_unique<OldKeep>(blocks));
		all.push_back(std::make_unique<Viaduct>(blocks));
		return all;
	}
}
