#pragma once

#include <array>
#include <set>
#include <string>

#include <glm/glm.hpp>

namespace Strates
{
	// The Scarecrows of a world: no hostile creature comes by itself near one of them, by night or by day. Those
	// that were there already, and raids, do not care.
	class Scarecrows
	{
	public:
		static constexpr float kReach = 24.0f;   // blocks, all around

		void Notice(const glm::ivec3& at) { m_All.insert({ at.x, at.y, at.z }); }   // one was put there
		void Forget(const glm::ivec3& at) { m_All.erase({ at.x, at.y, at.z }); }
		bool Guards(const glm::ivec3& at) const;
		std::size_t Count() const { return m_All.size(); }

		std::string Save() const;                 // "x y z|x y z|..."
		void Load(const std::string& text);

	private:
		std::set<std::array<int, 3>> m_All;
	};
}
