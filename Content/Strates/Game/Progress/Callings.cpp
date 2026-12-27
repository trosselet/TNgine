#include "Callings.h"

#include <algorithm>
#include <cmath>
#include <sstream>

namespace Strates
{
	namespace { float LearntFor(int rank) { return 12.0f * float(rank) * float(rank + 1); } }   // 24, 72, 144...

	const char* Callings::Name(Calling calling)
	{
		return calling == Calling::Delver ? "Delver" : calling == Calling::Keeper ? "Keeper" : "Wanderer";
	}

	int Callings::Rank(Calling calling) const
	{
		int rank = 0;
		while (rank < kHighest && m_Learnt[std::size_t(calling)] >= LearntFor(rank + 1)) ++rank;
		return rank;
	}

	float Callings::Progress(Calling calling) const
	{
		const int rank = Rank(calling);
		if (rank == kHighest) return 1.0f;
		return (m_Learnt[std::size_t(calling)] - LearntFor(rank)) / (LearntFor(rank + 1) - LearntFor(rank));
	}

	void Callings::Learn(Calling calling, float deed)
	{
		const int before = Rank(calling);
		m_Learnt[std::size_t(calling)] += deed;
		if (const int after = Rank(calling); after > before && OnRise) OnRise(calling, after);
	}

	void Callings::Visit(const glm::ivec3& at)
	{
		if (m_Visited.emplace(at.x >> 6, at.z >> 6).second) Learn(Calling::Wanderer, 6.0f);
	}

	std::string Callings::Save() const
	{
		std::ostringstream out;
		for (const float learnt : m_Learnt) out << learnt << ' ';
		for (const auto& [x, z] : m_Visited) out << x << ' ' << z << ' ';
		return out.str();
	}

	void Callings::Load(const std::string& text)
	{
		std::istringstream in(text);
		for (float& learnt : m_Learnt) if (float value; in >> value) learnt = std::max(0.0f, value);
		for (int x, z; in >> x >> z;) m_Visited.emplace(x, z);
	}
}
