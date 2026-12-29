#pragma once

#include <deque>
#include <vector>

#include <glm/glm.hpp>

#include <Game/Render/MapPicture.h>
#include <Game/Render/TileSet.h>

namespace Strates
{
	class World;

	// The small map: the land around the player, block by block, looked at a little each frame. Under the
	// ground it shows the cave one is in, as far as one could walk to, and nothing of the others.
	class NearMap
	{
	public:
		explicit NearMap(const TileSet& tiles) : m_Tiles(tiles) {}

		static constexpr int kPerUpdate = 128;        // new cells looked at in one frame, at most
		static constexpr int kAgain = 48;             // and known ones, looked at again
		static constexpr int kSight = 20;             // how far it sees under the ground, blocks

		// `closed`: this world has no sky, one is always under something.
		void Update(const World& world, const glm::vec3& feet, bool closed);
		void Forget();                                // another world
		bool Under() const { return m_Under; }

		void Draw(const glm::vec3& feet, float yaw, MapPicture& out) const;
		// What it shows there: linear light. Black where nothing is known.
		glm::vec3 ColorAt(int x, int z) const;

	private:
		static constexpr int kGrid = 128;             // cells kept, a power of two: they stay in place as one walks
		static constexpr int kNowhere = -1000;
		struct Cell
		{
			int X = 1 << 30, Z = 0;                   // which one it is
			int Top = kNowhere;                       // how high the ground is
			glm::vec3 Color{ 0.0f };
			std::uint32_t Shown = 0;                  // with its shade, packed
		};
		using Grid = std::vector<Cell>;
		static std::size_t IndexOf(int x, int z) { return std::size_t((x & (kGrid - 1)) + (z & (kGrid - 1)) * kGrid); }

		Cell FromAbove(const World& world, int x, int z);
		void Explore(const World& world, const glm::ivec3& feet, bool closed);
		glm::vec3 LookOf(const World& world, const glm::ivec3& at);   // the top of a block
		const Cell* Find(int x, int z) const;
		void Shade(int x, int z);                     // works out what is shown there
		void Look(const World& world, int x, int z);  // from above, at one more

		const TileSet& m_Tiles;
		std::vector<glm::vec3> m_Means;               // of the tiles; negative: not asked yet
		Grid m_Above = Grid(kGrid * kGrid);
		int m_Next = 0;                               // the cell to look at again

		// The cave: walked through again and again, shown when the walk is over.
		Grid m_Cave = Grid(kGrid * kGrid), m_Coming = Grid(kGrid * kGrid);
		std::deque<glm::ivec3> m_ToWalk;
		glm::ivec3 m_From{ 0 };
		bool m_Under = false;
		int m_Changing = 0;                           // frames since it seems to be the other way
	};
}
