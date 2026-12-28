#pragma once

#include <Game/Base/Types.h>

namespace Strates
{
	// What ties a creature to its friend: what it was told, what it learnt, what it wears.
	struct Bond
	{
		enum class Order : std::uint8_t { Follow, Wait, Guard };   // Guard: goes about a place and fights whoever comes

		Order Does = Order::Follow;
		int Deeds = 0;                 // blows given, and more for each foe that fell
		int Collar = 0;                // 0: none .. 3
		int Realm = 0;                 // of its post
		glm::vec3 Post{ 0.0f };

		static constexpr int kHighest = 10;
		static int Needed(int rank) { return 8 * rank * (rank + 1) / 2; }   // deeds, for that rank
		int Rank() const { int rank = 0; while (rank < kHighest && Deeds >= Needed(rank + 1)) ++rank; return rank; }
		float Bite() const { return 4.0f + 1.0f * float(Rank()) + 3.0f * float(Collar); }
		bool Posted() const { return Does != Order::Follow; }
		const char* Told() const { return Does == Order::Follow ? "comes with you" : Does == Order::Wait ? "waits here" : "guards this place"; }
	};
}
