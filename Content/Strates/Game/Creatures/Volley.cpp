#include "Volley.h"

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Player/BlockRay.h>
#include <Game/World/World.h>

namespace Strates
{
	void Volley::Throw(const glm::vec3& from, const glm::vec3& velocity, const Shot& shot)
	{
		if (m_Flying.size() < 64) m_Flying.push_back({ from, velocity, from, shot });
	}

	bool Volley::Land(Population& creatures, Flight& flight, const glm::vec3& at, Creature* who)
	{
		Shot& shot = flight.What;
		if (OnHit) OnHit(at, who != nullptr);
		if (who)
		{
			who->Afflict(shot.Burn, shot.Chill);
			creatures.Strike(*who, shot.Harm, flight.Origin);
			flight.Last = who;
		}
		if (shot.Burst > 0.0f)
		{
			creatures.StrikeAround(at, shot.Burst, shot.Harm, shot.Burn, shot.Chill, who);
			m_Puffs.push_back({ at, shot.Color, shot.Burst });
			if (OnBurst) OnBurst(at, shot);
			return true;
		}
		return !who || shot.Pierce-- <= 0;
	}

	void Volley::Update(const World& world, Population& creatures, float dt)
	{
		// What held an arrow is gone: it falls again.
		std::erase_if(m_Stuck, [&](Rest& rest)
		{
			if ((rest.Age += dt) > kStays) return true;
			if (!world.IsLoaded(rest.In) || world.TraitsAt(rest.In).Solid) return false;
			Throw(rest.At, glm::vec3(0.0f, -0.5f, 0.0f), rest.What);
			return true;
		});
		std::erase_if(m_Puffs, [&](Puff& puff) { return (puff.Age += dt) > kPuff; });
		std::erase_if(m_Flying, [&](Flight& flight)
		{
			if ((flight.Age += dt) > 5.0f) return true;
			flight.Velocity.y -= flight.What.Weight * dt;
			const float speed = glm::length(flight.Velocity), step = speed * dt;
			if (step <= 0.0f) return false;
			const glm::vec3 way = flight.Velocity / speed;
			const BlockHit wall = CastBlockRay(world, flight.At, way, step);
			// Plants do not stop it.
			const bool stopped = wall.Hit && world.TraitsAt(wall.Block).Solid;
			if (Creature* who = creatures.Aimed(flight.At, way, stopped ? wall.Distance : step, flight.Last, true))
				if (Land(creatures, flight, flight.At, who)) return true;
			if (stopped)
			{
				const glm::vec3 at = flight.At + way * std::max(0.0f, wall.Distance - 0.05f);
				Land(creatures, flight, at, nullptr);
				if (!flight.What.Leaves.empty() && m_Stuck.size() < 48) m_Stuck.push_back({ at, way, wall.Block, flight.What });
				return true;
			}
			flight.At += way * step;
			return false;
		});
	}

	std::vector<std::string> Volley::Collect(const glm::vec3& at, float reach)
	{
		std::vector<std::string> found;
		std::erase_if(m_Stuck, [&](const Rest& rest)
		{
			if (rest.Age < 0.4f || glm::length(rest.At - at) > reach) return false;
			found.push_back(rest.What.Leaves);
			return true;
		});
		return found;
	}

	void Volley::BuildArrow(std::vector<BodyPart>& out, const glm::vec3& at, const glm::vec3& way, const glm::vec3& color) const
	{
		BodyPart part;
		part.Turn = glm::mat3(glm::inverse(glm::lookAt(glm::vec3(0.0f), way + glm::vec3(1e-4f, 0.0f, 0.0f), glm::vec3(0, 1, 0))));
		part.Tile = m_Tile;
		part.Center = at - way * 0.30f;
		part.Half = { 0.018f, 0.018f, 0.30f };
		part.Color = { 0.70f, 0.50f, 0.40f };
		out.push_back(part);
		part.Center = at - way * 0.52f;
		part.Half = { 0.055f, 0.012f, 0.07f };
		part.Color = { 0.96f, 0.90f, 0.82f };
		out.push_back(part);
		part.Center = at;
		part.Half = { 0.035f, 0.035f, 0.05f };
		part.Color = color;
		part.Glow = 0.5f;
		out.push_back(part);
	}

	void Volley::Build(std::vector<BodyPart>& out) const
	{
		for (const Rest& rest : m_Stuck) BuildArrow(out, rest.At, rest.Way, rest.What.Color);
		for (const Flight& flight : m_Flying)
		{
			if (flight.What.As == Shot::Look::Arrow) { BuildArrow(out, flight.At, glm::normalize(flight.Velocity + glm::vec3(0.0f, 1e-4f, 0.0f)), flight.What.Color); continue; }
			BodyPart part;
			part.Center = flight.At;
			const glm::mat4 aim = glm::inverse(glm::lookAt(glm::vec3(0.0f), flight.Velocity + glm::vec3(1e-4f, 0.0f, 0.0f), glm::vec3(0, 1, 0)));
			part.Turn = glm::mat3(glm::rotate(aim, flight.Age * 14.0f, glm::vec3(0, 0, 1)));
			part.Color = flight.What.Color;
			part.Tile = m_Tile;
			part.Glow = 0.7f;
			switch (flight.What.As)
			{
			case Shot::Look::Orb:
				part.Glow = 1.0f;
				for (int i = 0; i < 3; ++i)   // a bright one, and its trail
				{
					part.Center = flight.At - flight.Velocity * (0.012f * float(i));
					part.Half = glm::vec3(0.15f - 0.04f * float(i));
					out.push_back(part);
				}
				continue;
			case Shot::Look::Flask: part.Half = { 0.10f, 0.10f, 0.13f }; break;
			default: part.Half = { 0.035f, 0.035f, 0.13f }; break;
			}
			out.push_back(part);
		}
		for (const Puff& puff : m_Puffs)
		{
			const float share = puff.Age / kPuff;
			for (int i = 0; i < 18; ++i)   // bits that fly apart and shrink
			{
				const float around = float(i) * 2.4f, up = 1.0f - 2.0f * (float(i) + 0.5f) / 18.0f, flat = std::sqrt(1.0f - up * up);
				BodyPart bit;
				bit.Center = puff.At + glm::vec3(std::sin(around) * flat, up, std::cos(around) * flat) * puff.Wide * std::sqrt(share);
				bit.Half = glm::vec3(0.05f + 0.16f * (1.0f - share) * puff.Wide * 0.4f);
				bit.Turn = glm::mat3(glm::rotate(glm::mat4(1.0f), around + share * 5.0f, glm::vec3(flat, up, 0.3f)));
				bit.Color = glm::mix(glm::vec3(1.0f, 0.95f, 0.75f), puff.Color, share);
				bit.Tile = m_Tile;
				bit.Glow = 1.0f;
				out.push_back(bit);
			}
		}
	}
}
