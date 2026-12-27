#pragma once

#include <array>
#include <functional>
#include <set>
#include <string>

#include <Game/Base/Types.h>

namespace Strates
{
	// What one becomes by doing: nothing to choose, each calling grows with its own deeds.
	enum class Calling { Delver, Keeper, Wanderer };   // digs, fights, goes far
	inline constexpr int kCallings = 3;

	class Callings
	{
	public:
		static constexpr int kHighest = 20;

		std::function<void(Calling, int rank)> OnRise;

		void Learn(Calling calling, float deed);
		// Each new place, 64 blocks wide, teaches the wanderer.
		void Visit(const glm::ivec3& at);

		int Rank(Calling calling) const;
		float Progress(Calling calling) const;   // 0..1 towards the next rank
		static const char* Name(Calling calling);

		// ---- What the ranks are worth ----
		float DigSpeed() const { return 1.0f + 0.04f * float(Rank(Calling::Delver)); }
		float SecondFind() const { return 0.02f * float(Rank(Calling::Delver)); }   // chance to find twice as much
		float Force() const { return 1.0f + 0.05f * float(Rank(Calling::Keeper)); }
		float Endurance() const { return 0.02f * float(Rank(Calling::Keeper)); }    // share of blows not felt
		float Pace() const { return 1.0f + 0.012f * float(Rank(Calling::Wanderer)); }

		std::string Save() const;
		void Load(const std::string& text);

	private:
		std::array<float, kCallings> m_Learnt = {};
		std::set<std::pair<int, int>> m_Visited;
	};
}
