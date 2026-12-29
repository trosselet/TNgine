#include "Scarecrows.h"

#include <algorithm>
#include <sstream>

namespace Strates
{
	bool Scarecrows::Guards(const glm::ivec3& at) const
	{
		return std::any_of(m_All.begin(), m_All.end(), [&](const std::array<int, 3>& one)
		{
			const glm::vec3 gap(glm::ivec3(one[0], one[1], one[2]) - at);
			return glm::dot(gap, gap) <= kReach * kReach;
		});
	}

	std::string Scarecrows::Save() const
	{
		std::string text;
		for (const auto& one : m_All) text += std::to_string(one[0]) + " " + std::to_string(one[1]) + " " + std::to_string(one[2]) + "|";
		return text;
	}

	void Scarecrows::Load(const std::string& text)
	{
		m_All.clear();
		std::istringstream all(text);
		for (std::string one; std::getline(all, one, '|');)
		{
			std::istringstream in(one);
			if (std::array<int, 3> at; in >> at[0] >> at[1] >> at[2]) m_All.insert(at);
		}
	}
}
