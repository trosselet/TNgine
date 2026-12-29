#include "Atlas.h"

#include <algorithm>
#include <sstream>

namespace Strates
{
	namespace { const glm::vec3 kBlank(-1.0f); }   // known, not drawn yet

	void Atlas::Update(const glm::vec3& player)
	{
		const int px = SquareOf(player.x), pz = SquareOf(player.z);
		for (int z = -kSight; z <= kSight; ++z)
			for (int x = -kSight; x <= kSight; ++x)
				if (x * x + z * z <= kSight * kSight && m_Squares.emplace(std::pair{ pz + z, px + x }, kBlank).second) m_ToDraw.push_back({ pz + z, px + x });
		for (int i = 0; i < kPerUpdate && !m_ToDraw.empty() && ColorAt; ++i)
		{
			const auto [z, x] = m_ToDraw.back();
			m_ToDraw.pop_back();
			m_Squares[{ z, x }] = ColorAt(x * kSquare + kSquare / 2, z * kSquare + kSquare / 2);
		}
	}

	void Atlas::Reveal(const glm::vec3& from, int squares)
	{
		const int px = SquareOf(from.x), pz = SquareOf(from.z);
		const auto far = [&](const std::pair<int, int>& at) { return (at.first - pz) * (at.first - pz) + (at.second - px) * (at.second - px); };
		for (int z = -squares; z <= squares; ++z)
			for (int x = -squares; x <= squares; ++x)
				if (x * x + z * z <= squares * squares && m_Squares.emplace(std::pair{ pz + z, px + x }, kBlank).second) m_ToDraw.push_back({ pz + z, px + x });
		std::stable_sort(m_ToDraw.begin(), m_ToDraw.end(), [&](const auto& a, const auto& b) { return far(a) > far(b); });   // taken from the end
	}

	const glm::vec3* Atlas::Find(int squareX, int squareZ) const
	{
		const auto it = m_Squares.find({ squareZ, squareX });
		return it != m_Squares.end() && it->second.x >= 0.0f ? &it->second : nullptr;
	}

	std::string Atlas::Save() const
	{
		std::ostringstream out;
		for (auto it = m_Squares.begin(); it != m_Squares.end();)
		{
			const int z = it->first.first, from = it->first.second;
			int to = from;
			for (++it; it != m_Squares.end() && it->first == std::pair{ z, to + 1 }; ++it) ++to;
			out << z << ' ' << from << ' ' << to << ' ';
		}
		return out.str();
	}

	void Atlas::Load(const std::string& text)
	{
		std::istringstream in(text);
		for (int z, from, to; in >> z >> from >> to;)
			for (int x = from; x <= to && to - from < 100000; ++x)
				if (m_Squares.emplace(std::pair{ z, x }, kBlank).second) m_ToDraw.push_back({ z, x });
	}
}
