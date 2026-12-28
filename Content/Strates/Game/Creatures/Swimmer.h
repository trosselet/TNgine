#pragma once

#include <cmath>

#include <Game/World/World.h>

#include "Creature.h"

namespace Strates
{
	// Weighs nothing in the water and never leaves it by itself. Derive from it to give one its ways.
	class Swimmer : public Creature
	{
	public:
		using Creature::Creature;
		bool Swims() const override { return true; }

	protected:
		float Gravity() const override { return m_Body.InFluid() ? 0.0f : 24.0f; }
		static bool Wet(const World& world, const glm::vec3& at) { return world.TraitsAt(BlockAt(at)).Fluid; }
		// Whether the player is there to be hunted: in the water too, and this one is no friend.
		bool Hunts(const Senses& senses) const { return senses.Prey && !m_Friend && !Kept && Wet(senses.Where, senses.Player + glm::vec3(0.0f, 0.3f, 0.0f)); }

		// What a friend does. False: nothing now.
		bool Attend(Senses& senses, float dt)
		{
			if (!m_Friend && !Kept) return false;
			const Duty duty = Attends(senses, dt);
			const glm::vec3 way = glm::normalize(duty.Toward + glm::vec3(1e-3f));
			if (duty.Fights) Swim(senses.Where, duty.Close ? glm::vec3(0.0f) : way * 5.6f, 5.0f, dt);
			else if (duty.Goes) Swim(senses.Where, way * (duty.Far > 9.0f ? 6.8f : 3.6f), 4.0f, dt);
			else if (duty.Stays) Swim(senses.Where, glm::vec3(0.0f), 4.0f, dt);
			return duty.Fights || duty.Goes || duty.Stays;
		}

		// Goes that way, but not out of the water nor into what stands there. False: it was turned back.
		bool Swim(const World& world, glm::vec3 wanted, float haste, float dt)
		{
			using glm::vec3;
			if (!m_Body.InFluid()) { m_Body.Velocity.x *= std::exp(-3.0f * dt); m_Body.Velocity.z *= std::exp(-3.0f * dt); return false; }
			const vec3 middle = m_Body.Position + vec3(0.0f, m_Body.Height * 0.5f, 0.0f);
			bool free = true;
			if (const vec3 flat(wanted.x, 0.0f, wanted.z); glm::length(flat) > 0.05f && !Wet(world, middle + glm::normalize(flat) * (m_Body.Width * 0.5f + 0.7f))) { wanted.x = wanted.z = 0.0f; wanted.y = std::max(wanted.y, 0.8f); free = false; }
			if (wanted.y > -0.4f && !Wet(world, m_Body.Position + vec3(0.0f, m_Body.Height + 0.7f, 0.0f))) wanted.y = -0.4f;
			m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-haste * dt));
			if (glm::length(glm::vec2(wanted.x, wanted.z)) > 0.1f) TurnTo(std::atan2(wanted.x, wanted.z), 5.0f, dt);
			return free;
		}
	};

	// What a school of them does together.
	struct School
	{
		float Heading = 0.0f, Until = 0.0f, Rise = 0.0f;
		void Advance(Random& dice, float dt)
		{
			if ((Until -= dt * 0.2f) > 0.0f) return;
			Until = 1.0f + dice.Unit();
			Heading += 2.4f * (dice.Unit() - 0.5f);
			Rise = dice.Unit() - 0.5f;
		}
	};
}
