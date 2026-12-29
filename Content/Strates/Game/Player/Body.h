#pragma once

#include <utility>

#include <Game/Base/Types.h>

namespace Strates
{
	class World;

	// An upright box that moves among the blocks: walks, falls, swims, never enters a solid cell.
	class Body
	{
	public:
		glm::vec3 Position{ 0.0f };   // between the feet
		glm::vec3 Velocity{ 0.0f };
		float Width = 0.6f, Height = 1.75f;
		bool Careful = false;         // on the ground, it does not step off an edge

		glm::vec3 Low() const { return Position - glm::vec3(Width * 0.5f, 0.0f, Width * 0.5f); }
		glm::vec3 High() const { return Position + glm::vec3(Width * 0.5f, Height, Width * 0.5f); }
		bool OnGround() const { return m_OnGround; }
		bool InFluid() const { return m_InFluid; }
		bool InHot() const { return m_InHot; }      // and that one burns

		// Moves by Velocity x dt, one axis after the other, stopping at what is solid.
		void Move(const World& world, float dt);
		// Taken along by what it stands on.
		void Carry(const World& world, const glm::vec3& motion);
		// How much it went up low steps since last asked: the eye follows gently.
		float TakeClimbed() { return std::exchange(m_Climbed, 0.0f); }
		bool Overlaps(const World& world, const glm::vec3& position) const;

	private:
		// Calls fn(box) for each solid box it would be in, there. Doors and the like that it is already in do
		// not count: closed on someone, they let go of them.
		template <class Fn> void Meet(const World& world, const glm::vec3& position, bool all, Fn&& fn) const;
		bool Free(const World& world, const glm::vec3& position) const;
		bool Holds(const World& world, const glm::vec3& position) const;   // something is under it there, a low step down at most
		void Slide(const World& world, int axis, float distance);
		bool m_OnGround = false, m_InFluid = false, m_InHot = false;
		float m_Climbed = 0.0f;
	};
}
