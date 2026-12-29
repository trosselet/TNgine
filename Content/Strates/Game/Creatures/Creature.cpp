#include "Creature.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates
{
	void Creature::Update(Senses& senses, float dt)
	{
		m_Chill = std::max(0.0f, m_Chill - dt);
		if (m_Chill > 0.0f) dt *= 0.45f;   // numb: everything it does is slower
		if (m_Elite) dt *= m_Elite->Haste;
		m_Age += dt;
		m_Flash = std::max(0.0f, m_Flash - dt * 4.0f);
		m_Shoved = std::max(0.0f, m_Shoved - dt);
		m_Braced = std::max(0.0f, m_Braced - dt);
		m_Steady = std::max(0.0f, m_Steady - dt);
		if (m_Shoved <= 0.0f) Think(senses, dt);
		m_Body.Velocity.y = std::max(m_Body.Velocity.y - Gravity() * dt, -40.0f);
		if (m_Body.InFluid() && Floats()) m_Body.Velocity.y = std::min(m_Body.Velocity.y + 40.0f * dt, 2.0f);   // floats
		if (Ghostly()) m_Body.Position += m_Body.Velocity * dt;
		else m_Body.Move(senses.Where, dt);
	}

	void Creature::Strike(float strength, const glm::vec3& from)
	{
		m_Vigour -= strength;
		m_Flash = 1.0f;
		if (m_Braced > 0.0f) return;   // it holds its ground: a rain of blows does not keep it away
		m_Braced = kBraced;
		m_Shoved = std::max(m_Shoved, 0.22f);
		glm::vec3 away = m_Body.Position - from;
		away.y = 0.0f;
		if (glm::dot(away, away) > 0.0001f) away = glm::normalize(away) * 5.0f;
		m_Body.Velocity = glm::vec3(away.x, 4.0f, away.z);
	}

	void Creature::Daze(const glm::vec3& from, float seconds, bool always)
	{
		if (!always && m_Steady > 0.0f) return;
		m_Steady = seconds + 1.8f;
		glm::vec3 away = m_Body.Position - from;
		away.y = 0.0f;
		m_Flash = 1.0f;
		if (Greatness() >= 0.0f) { m_Shoved = std::max(m_Shoved, 0.25f * seconds); return; }
		m_Shoved = std::max(m_Shoved, seconds);
		if (glm::dot(away, away) > 0.0001f) away = glm::normalize(away) * 4.0f;
		m_Body.Velocity = glm::vec3(away.x, 3.0f, away.z);
	}

	void Creature::Afflict(float burn, float chill)
	{
		if (!Suffers()) return;
		if (burn > 0.0f && !Fireproof()) { m_Burn = std::max(m_Burn, burn); m_Chill = 0.0f; }
		if (chill > 0.0f) { m_Chill = std::max(m_Chill, chill); m_Burn = 0.0f; }
	}

	bool Creature::Smoulder(float dt)
	{
		if (Alive() && m_Body.InHot() && !Fireproof() && !m_Friend && Suffers()) { m_Burn = 1.5f; m_Vigour -= 10.0f * dt; }
		if (m_Burn <= 0.0f || !Alive()) return m_Burn > 0.0f && !Alive();
		m_Burn = m_Body.InFluid() && !m_Body.InHot() ? 0.0f : m_Burn - dt;
		m_Vigour -= 4.0f * dt;
		return !Alive();
	}

	BodyPart Creature::Part(std::uint16_t tile, glm::vec3 center, glm::vec3 half, glm::vec3 color, glm::vec3 angles) const
	{
		glm::mat4 own = glm::rotate(glm::mat4(1.0f), Yaw, glm::vec3(0, 1, 0));
		BodyPart part;
		part.Center = m_Body.Position + glm::vec3(own * glm::vec4(center, 0.0f));
		own = glm::rotate(own, angles.y, glm::vec3(0, 1, 0));
		own = glm::rotate(own, angles.x, glm::vec3(1, 0, 0));
		own = glm::rotate(own, angles.z, glm::vec3(0, 0, 1));
		part.Turn = glm::mat3(own);
		part.Half = half;
		part.Tile = tile;
		if (m_Elite) color = glm::mix(color, m_Elite->Color, 0.45f);
		part.Color = glm::mix(color, glm::vec3(1.6f, 0.7f, 0.5f), m_Flash * 0.7f);
		if (m_Burn > 0.0f) part.Color = glm::mix(part.Color, glm::vec3(1.7f, 0.65f, 0.2f), 0.45f + 0.2f * std::sin(m_Age * 17.0f));
		if (m_Chill > 0.0f) part.Color = glm::mix(part.Color, glm::vec3(0.6f, 0.95f, 1.5f), 0.5f);
		return part;
	}

	void Creature::TurnTo(float yaw, float speed, float dt)
	{
		const float gap = std::remainder(yaw - Yaw, 6.2831853f);
		Yaw = std::remainder(Yaw + glm::clamp(gap, -speed * dt, speed * dt), 6.2831853f);
	}

	void Walker::Strike(float strength, const glm::vec3& from)
	{
		Creature::Strike(strength, from);
		m_Afraid = 5.0f;
		m_Danger = from;
	}

	void Walker::Carry(const glm::vec3& at, float yaw, float dt)
	{
		m_Stride += glm::length(glm::vec2(at.x - m_Body.Position.x, at.z - m_Body.Position.z));
		Creature::Carry(at, yaw, dt);
	}

	void Walker::Think(Senses& senses, float dt)
	{
		if ((m_Afraid -= dt) > 0.0f)
		{
			const glm::vec3 away = m_Body.Position - m_Danger;
			Go(senses.Where, std::atan2(away.x, away.z), m_Flight, dt);
			return;
		}
		if ((m_Friend || Kept) && Attend(senses, dt)) return;
		if ((m_Until -= dt) <= 0.0f)
		{
			m_Strolling = senses.Dice.Chance(0.55f);
			m_Until = 1.5f + senses.Dice.Unit() * 4.0f;
			m_Goal = Yaw + (senses.Dice.Unit() - 0.5f) * 3.5f;
		}
		Go(senses.Where, m_Goal, m_Strolling ? m_Pace : 0.0f, dt);
	}

	Creature::Duty Creature::Attends(Senses& senses, float dt)
	{
		Duty duty;
		m_Jaws -= dt;
		const auto far = [this](const glm::vec3& gap) { return Swims() ? glm::length(gap) : glm::length(glm::vec2(gap.x, gap.z)); };
		if (senses.Foe)
		{
			const Body& foe = senses.Foe->GetBody();
			duty.Toward = foe.Position - m_Body.Position;
			duty.Far = far(duty.Toward);
			const float reach = 0.5f * (foe.Width + m_Body.Width) + 0.7f;
			duty.Fights = true;
			duty.Close = duty.Far <= reach;
			if (duty.Far < reach + 0.25f && duty.Toward.y > -m_Body.Height - 0.6f && duty.Toward.y < m_Body.Height + 1.2f && m_Jaws <= 0.0f)
			{
				m_Jaws = 1.0f;
				senses.Bites = true;
			}
			return duty;
		}
		const bool waits = Tie.Does == Bond::Order::Wait, guards = Tie.Does == Bond::Order::Guard;
		duty.Toward = (Tie.Posted() ? Tie.Post : senses.Player) - m_Body.Position;
		duty.Far = far(duty.Toward);
		m_Following = duty.Far > (waits ? (m_Following ? 0.6f : 1.4f) : guards ? (m_Following ? 2.0f : 6.0f) : m_Following ? 3.0f : 5.0f);
		duty.Goes = m_Following;
		duty.Stays = waits && !m_Following;
		return duty;
	}

	bool Walker::Attend(Senses& senses, float dt)
	{
		const Duty duty = Attends(senses, dt);
		if (duty.Fights || duty.Goes) m_Goal = std::atan2(duty.Toward.x, duty.Toward.z);
		if (duty.Fights)
		{
			Go(senses.Where, m_Goal, duty.Close ? 0.0f : 6.4f, dt);
			if (senses.Bites && m_Body.OnGround()) m_Body.Velocity.y = 3.6f;   // throws itself at it
		}
		else if (duty.Goes) Go(senses.Where, m_Goal, duty.Far > 9.0f ? 7.5f : Tie.Does == Bond::Order::Wait ? 2.2f : 4.4f, dt);
		else if (duty.Stays) Go(senses.Where, Yaw, 0.0f, dt);
		return duty.Fights || duty.Goes || duty.Stays;
	}

	void Walker::Go(const World& world, float yaw, float speed, float dt)
	{
		TurnTo(yaw, 4.0f, dt);
		const glm::vec3 ahead(std::sin(Yaw), 0.0f, std::cos(Yaw));
		glm::vec3& velocity = m_Body.Velocity;
		if (speed > 0.0f)
		{
			// A step up: over it. A drop of more than two blocks: not that way.
			const glm::vec3 next = m_Body.Position + ahead * (m_Body.Width * 0.5f + 0.35f);
			const glm::ivec3 front = BlockAt(next + glm::vec3(0.0f, 0.2f, 0.0f));
			if (m_Body.OnGround() && world.TraitsAt(front).Solid)
			{
				int high = 1;
				while (high <= m_Leaps && world.TraitsAt(front + glm::ivec3(0, high, 0)).Solid) ++high;
				if (high > m_Leaps) m_Goal = Yaw + 1.9f;
				else velocity.y = high == 1 ? 7.8f : 10.8f;
			}
			else if (m_Body.OnGround())
			{
				int drop = 0;
				while (drop < m_Drops + 2 && !world.TraitsAt(front - glm::ivec3(0, drop + 1, 0)).Solid) ++drop;
				if (drop > m_Drops && m_Afraid <= 0.0f) { m_Goal = Yaw + 2.4f; speed = 0.0f; }
			}
		}
		const float grip = 1.0f - std::exp(-8.0f * dt);
		velocity.x += (ahead.x * speed - velocity.x) * grip;
		velocity.z += (ahead.z * speed - velocity.z) * grip;
		m_Stride += glm::length(glm::vec2(velocity.x, velocity.z)) * dt;
	}
}
