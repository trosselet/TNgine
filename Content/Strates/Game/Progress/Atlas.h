#pragma once

#include <cmath>
#include <functional>
#include <map>
#include <string>
#include <vector>

#include <Game/Base/Types.h>

namespace Strates
{
	// The map one draws by going there: the land in squares of 16 blocks, with the colours of its beds.
	class Atlas
	{
	public:
		static constexpr int kSquare = 16, kSight = 5;   // squares seen around the player
		static constexpr int kPerUpdate = 4;             // squares drawn at most in one frame

		// The colour of the land at a place; asked once for each square.
		std::function<glm::vec3(int x, int z)> ColorAt;

		void Update(const glm::vec3& player);
		// Seen from afar, that many squares around; the nearest are drawn first.
		void Reveal(const glm::vec3& from, int squares);
		const glm::vec3* Find(int squareX, int squareZ) const;
		std::size_t Count() const { return m_Squares.size(); }
		static int SquareOf(float at) { return int(std::floor(at / float(kSquare))); }

		// Runs of squares, "z from to z from to...". Drawn again little by little after loading.
		std::string Save() const;
		void Load(const std::string& text);

	private:
		std::map<std::pair<int, int>, glm::vec3> m_Squares;    // z, x
		void Sort(int squareX, int squareZ);                   // the nearest there drawn first
		std::vector<std::pair<int, int>> m_ToDraw;             // taken from the end
		bool m_Loaded = false;
	};
}
