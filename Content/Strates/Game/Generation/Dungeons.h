#pragma once

#include <array>
#include <functional>
#include <map>
#include <mutex>
#include <optional>

#include "Feature.h"

namespace Strates
{
	// Rooms in a square, five by five, linked by doorways; one leads up to the light, the furthest is locked.
	struct Dungeon
	{
		static constexpr int kRooms = 5, kPitch = 10, kSize = kRooms * kPitch + 1, kTall = 5;   // kPitch: a room and one of its walls
		enum class Room : std::uint8_t { Entry, Key, Hoard, Spikes, Nest, Books, Pool, Pillars };
		enum class Way : std::uint8_t { Wall, Open, Locked };

		glm::ivec3 Corner{ 0 };   // its lowest x and z; y: the floor
		int Entry = 0;            // the room of the stair
		int Ground = 0;           // the height of the land over it
		std::uint32_t Seed = 0;
		std::array<Room, kRooms * kRooms> Rooms{};
		std::array<Way, kRooms * kRooms> East{}, South{};   // from a room to the next along X, along Z

		glm::ivec3 MiddleOf(int room) const { return Corner + glm::ivec3(room % kRooms * kPitch + 5, 0, room / kRooms * kPitch + 5); }
		bool Covers(int x, int z, int margin) const { return x >= Corner.x - margin && z >= Corner.z - margin && x < Corner.x + kSize + margin && z < Corner.z + kSize + margin; }
		void Plan(int entry);     // draws the rooms and the ways, from the seed
	};

	// Where the dungeons are: at most one in each square, never across two.
	class Dungeons
	{
	public:
		static constexpr int kSpacing = 176;
		using Heights = std::function<int(int x, int z)>;
		using Allows = std::function<bool(const Dungeon&)>;

		Dungeons(const BlockRegistry& blocks, std::uint32_t seed);
		// `allows`: whether nothing else is in the way. Kept once known: always ask with the same land.
		std::optional<Dungeon> In(int squareX, int squareZ, const Heights& ground, const Allows& allows) const;
		void Place(ColumnBuilder& out, const Dungeon& dungeon) const;
		static int Square(int v) { return v >= 0 ? v / kSpacing : -((-v + kSpacing - 1) / kSpacing); }

	private:
		void Furnish(ColumnBuilder& out, const Dungeon& dungeon, int room) const;
		void Stair(ColumnBuilder& out, const Dungeon& dungeon) const;

		std::uint32_t m_Seed;
		BlockId m_Wall, m_Dark, m_Inlay, m_Lock, m_Spikes, m_Nest, m_KeyChest, m_Hoard, m_Guarded, m_Cache, m_Books, m_Candle, m_Lamp, m_Water;
		mutable std::mutex m_Guard;
		mutable std::map<std::pair<int, int>, std::optional<Dungeon>> m_Known;
	};
}
