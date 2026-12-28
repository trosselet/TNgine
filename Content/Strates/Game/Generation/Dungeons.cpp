#include "Dungeons.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace Strates
{
	using glm::ivec3;

	void Dungeon::Plan(int entry)
	{
		constexpr int kAll = kRooms * kRooms;
		Entry = entry;
		Random dice(Seed);
		East.fill(Way::Wall);
		South.fill(Way::Wall);
		const auto way = [&](int a, int b) -> Way& { return std::abs(a - b) == 1 ? East[std::size_t(std::min(a, b))] : South[std::size_t(std::min(a, b))]; };
		const auto beside = [](int room, int side)   // -1: out of it
		{
			const int x = room % kRooms + (side == 0) - (side == 1), z = room / kRooms + (side == 2) - (side == 3);
			return x < 0 || z < 0 || x >= kRooms || z >= kRooms ? -1 : x + z * kRooms;
		};

		// Every room can be reached, by one way only.
		std::array<int, kAll> depth;
		depth.fill(-1);
		std::vector<int> path{ entry };
		depth[std::size_t(entry)] = 0;
		std::array<int, kAll> links{};
		while (!path.empty())
		{
			const int here = path.back(), turn = dice.Range(0, 3);
			int next = -1;
			for (int i = 0; i < 4 && next < 0; ++i) if (const int side = beside(here, (turn + i) % 4); side >= 0 && depth[std::size_t(side)] < 0) next = side;
			if (next < 0) { path.pop_back(); continue; }
			depth[std::size_t(next)] = depth[std::size_t(here)] + 1;
			way(here, next) = Way::Open;
			++links[std::size_t(here)];
			++links[std::size_t(next)];
			path.push_back(next);
		}
		// The two furthest dead ends: what is kept, and what opens it.
		int hoard = -1, key = -1;
		for (int i = 0; i < kAll; ++i) if (i != entry && links[std::size_t(i)] == 1 && (hoard < 0 || depth[std::size_t(i)] > depth[std::size_t(hoard)])) hoard = i;
		for (int i = 0; i < kAll; ++i) if (i != entry && i != hoard && (key < 0 || links[std::size_t(i)] < links[std::size_t(key)] || (links[std::size_t(i)] == links[std::size_t(key)] && depth[std::size_t(i)] > depth[std::size_t(key)]))) key = i;
		for (int side = 0; side < 4; ++side) if (const int by = beside(hoard, side); by >= 0 && way(hoard, by) == Way::Open) way(hoard, by) = Way::Locked;
		// A few more ways, to get lost.
		for (int i = 0; i < 5; ++i)
			if (const int room = dice.Range(0, kAll - 1), by = beside(room, dice.Range(0, 3)); by >= 0 && room != hoard && by != hoard) way(room, by) = Way::Open;
		const Room kinds[] = { Room::Spikes, Room::Nest, Room::Books, Room::Pool, Room::Pillars, Room::Spikes, Room::Nest, Room::Pillars };
		for (Room& room : Rooms) room = kinds[dice.Range(0, 7)];
		Rooms[std::size_t(entry)] = Room::Entry;
		Rooms[std::size_t(key)] = Room::Key;
		Rooms[std::size_t(hoard)] = Room::Hoard;
	}

	Dungeons::Dungeons(const BlockRegistry& blocks, std::uint32_t seed)
		: m_Seed(seed), m_Wall(blocks.Find("brique_donjon")), m_Dark(blocks.Find("nuitee")), m_Inlay(blocks.Find("marqueterie")), m_Lock(blocks.Find("porte_scellee")), m_Spikes(blocks.Find("pointes")), m_Nest(blocks.Find("nid")),
		m_KeyChest(blocks.Find("coffre_cle")), m_Hoard(blocks.Find("tresor")), m_Guarded(blocks.Find("reliquaire")), m_Cache(blocks.Find("cache")), m_Books(blocks.Find("bibliotheque")), m_Candle(blocks.Find("bougie")),
		m_Lamp(blocks.Find("bulbe")), m_Water(blocks.Find("eau")) {}

	std::optional<Dungeon> Dungeons::In(int squareX, int squareZ, const Heights& ground, const Allows& allows) const
	{
		{
			const std::lock_guard lock(m_Guard);
			if (const auto known = m_Known.find({ squareX, squareZ }); known != m_Known.end()) return known->second;
		}
		std::optional<Dungeon> found;
		Random dice(HashCell(squareX, 71, squareZ, m_Seed));
		const bool any = dice.Chance(0.7f);
		for (int i = 0; any && i < 12 && !found; ++i)
		{
			Dungeon dungeon;
			dungeon.Corner = { squareX * kSpacing + dice.Range(4, kSpacing - Dungeon::kSize - 4), 0, squareZ * kSpacing + dice.Range(4, kSpacing - Dungeon::kSize - 4) };
			dungeon.Seed = dice.Next();
			const int entry = dice.Range(0, Dungeon::kRooms * Dungeon::kRooms - 1);
			const ivec3 stair = dungeon.MiddleOf(entry);
			dungeon.Ground = ground(stair.x, stair.z);
			if (dungeon.Ground <= kSeaLevel + 1 || dungeon.Ground > 80) continue;
			bool even = true;
			for (const int dx : { -3, 3 }) for (const int dz : { -3, 3 }) even &= std::abs(ground(stair.x + dx, stair.z + dz) - dungeon.Ground) <= 1;
			int lowest = 1000;
			for (int z = 0; z <= Dungeon::kSize; z += 10) for (int x = 0; x <= Dungeon::kSize; x += 10) lowest = std::min(lowest, ground(dungeon.Corner.x + x, dungeon.Corner.z + z));
			dungeon.Corner.y = std::min(dungeon.Ground - 14, lowest - Dungeon::kTall - 8);
			dungeon.Corner.y = std::min(dungeon.Corner.y, 24);
			if (!even || dungeon.Corner.y < 8 || !allows(dungeon)) continue;
			dungeon.Plan(entry);
			found = dungeon;
		}
		const std::lock_guard lock(m_Guard);
		return m_Known.emplace(std::pair{ squareX, squareZ }, found).first->second;
	}

	void Dungeons::Place(ColumnBuilder& out, const Dungeon& dungeon) const
	{
		constexpr int kPitch = Dungeon::kPitch, kRooms = Dungeon::kRooms, kTall = Dungeon::kTall;
		const ivec3 origin = out.Origin();
		// The shell, its walls and its ways.
		for (int z = 0; z < kSectionSize; ++z)
			for (int x = 0; x < kSectionSize; ++x)
			{
				const int dx = origin.x + x - dungeon.Corner.x, dz = origin.z + z - dungeon.Corner.z;
				if (dx < 0 || dz < 0 || dx >= Dungeon::kSize || dz >= Dungeon::kSize) continue;
				const int cx = dx % kPitch, cz = dz % kPitch, rx = dx / kPitch, rz = dz / kPitch;
				Dungeon::Way way = Dungeon::Way::Open;
				if (cx == 0 || cz == 0)
				{
					way = Dungeon::Way::Wall;
					if (cx == 0 && cz >= 4 && cz <= 6 && rx > 0 && rx < kRooms) way = dungeon.East[std::size_t(rx - 1 + rz * kRooms)];
					if (cz == 0 && cx >= 4 && cx <= 6 && rz > 0 && rz < kRooms) way = dungeon.South[std::size_t(rx + (rz - 1) * kRooms)];
				}
				const bool room = cx != 0 && cz != 0;
				for (int y = -2; y <= kTall + 2; ++y)
				{
					BlockId block = m_Wall;
					if (y == 0) block = (dx + dz) % 2 == 0 ? m_Dark : room && (cx == 1 || cz == 1 || cx == kPitch - 1 || cz == kPitch - 1) ? m_Inlay : m_Wall;
					else if (y > 0 && y <= kTall && (room || (way != Dungeon::Way::Wall && y <= 3))) block = way == Dungeon::Way::Locked && !room ? m_Lock : kAir;
					out.Set(x, dungeon.Corner.y + y, z, block);
				}
			}
		for (int room = 0; room < kRooms * kRooms; ++room)
			if (const ivec3 near = glm::abs(dungeon.MiddleOf(room) - origin - ivec3(kSectionSize / 2)); near.x <= kSectionSize / 2 + 6 && near.z <= kSectionSize / 2 + 6) Furnish(out, dungeon, room);
		Stair(out, dungeon);
	}

	void Dungeons::Furnish(ColumnBuilder& out, const Dungeon& dungeon, int room) const
	{
		const ivec3 middle = dungeon.MiddleOf(room);
		Random dice(HashCell(room, 72, 0, dungeon.Seed));
		const auto set = [&](int x, int y, int z, BlockId block, int meta = 0) { out.SetWorld(middle + ivec3(x, y, z), block, std::uint8_t(meta)); };
		const auto corners = [&](int far, const auto& put) { for (const int x : { -far, far }) for (const int z : { -far, far }) put(x, z); };
		const Dungeon::Room kind = dungeon.Rooms[std::size_t(room)];
		if (kind == Dungeon::Room::Entry || kind == Dungeon::Room::Key || kind == Dungeon::Room::Hoard || dice.Chance(0.55f)) corners(4, [&](int x, int z) { set(x, 1, z, m_Candle); });
		switch (kind)
		{
		case Dungeon::Room::Entry: break;
		case Dungeon::Room::Key:
			set(0, 1, 0, m_KeyChest);
			set(-3, 1, 3, m_Nest);
			for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) if (x || z) set(x, 1, z, m_Spikes);
			break;
		case Dungeon::Room::Hoard:
			for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) set(x, 0, z, m_Lamp);
			set(0, 1, 0, m_Hoard);
			corners(3, [&](int x, int z) { for (int y = 1; y <= Dungeon::kTall; ++y) set(x, y, z, m_Dark); });
			set(-2, 1, 0, m_Cache);
			set(2, 1, 0, m_Guarded);
			set(0, 1, -3, m_Dark);
			set(0, 2, -3, m_Nest, 1);   // seen over the chest
			break;
		case Dungeon::Room::Spikes:
			for (int z = -4; z <= 4; ++z) for (int x = -4; x <= 4; ++x) if (std::max(std::abs(x), std::abs(z)) < 4 && dice.Chance(0.5f)) set(x, 1, z, m_Spikes);
			break;
		case Dungeon::Room::Nest:
			set(0, 1, 0, m_Nest);
			corners(2, [&](int x, int z) { for (int y = 1; y <= Dungeon::kTall; ++y) set(x, y, z, m_Wall); });
			if (dice.Chance(0.5f)) set(3, 1, 3, m_Cache);
			break;
		case Dungeon::Room::Books:
			for (int k = 2; k <= 3; ++k)
				for (const int side : { -k, k })
					for (int y = 1; y <= 3; ++y) { set(side, y, 4, m_Books); set(side, y, -4, m_Books); set(4, y, side, m_Books); set(-4, y, side, m_Books); }
			if (dice.Chance(0.4f)) set(0, 1, 0, m_Cache);
			break;
		case Dungeon::Room::Pool:
			for (int z = -2; z <= 2; ++z) for (int x = -2; x <= 2; ++x) { set(x, 0, z, m_Water); set(x, -1, z, x == 0 && z == 0 ? m_Lamp : m_Dark); }
			break;
		case Dungeon::Room::Pillars:
			corners(2, [&](int x, int z) { for (int y = 1; y <= Dungeon::kTall; ++y) set(x, y, z, y == 3 ? m_Inlay : m_Dark); });
			break;
		}
	}

	void Dungeons::Stair(ColumnBuilder& out, const Dungeon& dungeon) const
	{
		const ivec3 floor = dungeon.MiddleOf(dungeon.Entry);
		const int deep = dungeon.Ground - floor.y;
		const auto set = [&](int x, int y, int z, BlockId block) { out.SetWorld(floor + ivec3(x, y, z), block); };
		if (const ivec3 near = glm::abs(floor - out.Origin() - ivec3(kSectionSize / 2)); near.x > kSectionSize / 2 + 4 || near.z > kSectionSize / 2 + 4) return;
		// Room at the top.
		for (int y = 1; y <= 9; ++y) for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x) set(x, deep + y, z, kAir);
		for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x) for (int y = -2; y <= 0; ++y) set(x, deep + y, z, m_Wall);
		// Eight steps a turn around a post.
		static const glm::ivec2 ring[8] = { { 1, 0 }, { 1, 1 }, { 0, 1 }, { -1, 1 }, { -1, 0 }, { -1, -1 }, { 0, -1 }, { 1, -1 } };
		for (int y = 1; y <= deep; ++y)
		{
			for (int z = -2; z <= 2; ++z)
				for (int x = -2; x <= 2; ++x)
				{
					const bool edge = std::max(std::abs(x), std::abs(z)) == 2;
					if (edge && y <= Dungeon::kTall) continue;
					set(x, y, z, edge ? m_Wall : kAir);
				}
			set(0, y, 0, m_Wall);
			set(ring[y % 8].x, y, ring[y % 8].y, m_Wall);
		}
		// Four posts and a roof, seen from far.
		for (const int x : { -3, 3 }) for (const int z : { -3, 3 }) for (int y = 1; y <= 4; ++y) set(x, deep + y, z, y == 3 ? m_Inlay : m_Wall);
		for (int z = -3; z <= 3; ++z) for (int x = -3; x <= 3; ++x) set(x, deep + 5, z, m_Wall);
		for (int z = -1; z <= 1; ++z) for (int x = -1; x <= 1; ++x) set(x, deep + 6, z, x || z ? m_Wall : m_Lamp);
		set(0, deep + 4, 0, m_Lamp);
	}
}
