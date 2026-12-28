#include "Angling.h"

#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates
{
	using glm::vec3;

	void Angling::Throw(const vec3& from, const vec3& forward)
	{
		m_Out = true;
		m_Floating = false;
		m_Bite = m_Age = 0.0f;
		m_At = from + forward * 0.5f;
		m_Velocity = forward * 13.0f + vec3(0.0f, 3.0f, 0.0f);
		m_Wait = 4.0f + 9.0f * m_Dice.Unit();
	}

	std::string Angling::Pull(const Waters& where)
	{
		const bool caught = Bites();
		Cut();
		return caught ? Catch(where, m_Dice) : std::string();
	}

	const char* Angling::Catch(const Waters& where, Random& dice)
	{
		// Things sunk long ago, now and then.
		if (dice.Chance(0.10f))
		{
			static const char* const sunk[] = { "echo", "eclat_luminelle", "vitrail", "perlune", "plaque_ferrane", "eclat_verdine" };
			return sunk[dice.Range(0, int(std::size(sunk)) - 1)];
		}
		if (where.Above) return dice.Chance(0.75f) ? "voilefin" : "anguille";
		if (where.Under) return dice.Chance(0.70f) ? "aveugline" : "anguille";
		if (where.Night > 0.5f && dice.Chance(0.5f)) return "anguille";
		if (where.Heat < -0.3f && dice.Chance(0.6f)) return "givrelle";
		if (where.Heat > 0.3f && dice.Chance(0.6f)) return "corallin";
		return "raie_schiste";
	}

	void Angling::Update(const World& world, const vec3& hand, float dt)
	{
		if (!m_Out) return;
		m_Age += dt;
		if (glm::length(m_At - hand) > kLongest || !world.IsLoaded(BlockAt(m_At))) { Cut(); return; }
		const glm::ivec3 cell = BlockAt(m_At);
		if (world.TraitsAt(cell).Hot) { Cut(); return; }   // the line burns
		const bool wet = world.TraitsAt(cell).Fluid;
		if (wet && !m_Floating && Heard) Heard(Sound::Splash, m_At);
		m_Floating = wet || (m_Floating && world.TraitsAt(BlockAt(m_At - vec3(0.0f, 0.15f, 0.0f))).Fluid);
		if (!m_Floating)
		{
			m_Bite = 0.0f;
			m_Velocity.y -= 16.0f * dt;
			const vec3 next = m_At + m_Velocity * dt;
			if (world.TraitsAt(BlockAt(next)).Solid) m_Velocity = vec3(0.0f);   // on the bank: nothing comes there
			else m_At = next;
			return;
		}
		// At the top of the water, or a little under when something pulls.
		int top = cell.y;
		if (!wet) --top;
		while (world.TraitsAt({ cell.x, top + 1, cell.z }).Fluid) ++top;
		const float surface = float(top) + 0.92f + 0.03f * std::sin(m_Age * 2.2f) - (Bites() ? 0.30f + 0.08f * std::sin(m_Age * 24.0f) : 0.0f);
		m_Velocity = vec3(0.0f);
		m_At.y += (surface - m_At.y) * (1.0f - std::exp(-9.0f * dt));
		if (m_Bite > 0.0f) { if ((m_Bite -= dt) <= 0.0f) m_Wait = 3.0f + 7.0f * m_Dice.Unit(); }   // gone
		else if ((m_Wait -= dt) <= 0.0f)
		{
			m_Bite = kBite;
			if (Heard) Heard(Sound::Splash, m_At);
		}
	}

	void Angling::Build(const World& world, const vec3& hand, std::uint16_t tile, std::vector<BodyPart>& out) const
	{
		if (!m_Out) return;
		const std::uint8_t light = world.GetLight(BlockAt(m_At + vec3(0.0f, 0.4f, 0.0f)));
		const auto add = [&](const vec3& at, const vec3& half, const vec3& color, const glm::mat3& turn, float glow)
		{
			BodyPart part;
			part.Center = at;
			part.Half = half;
			part.Color = color;
			part.Turn = turn;
			part.Tile = tile;
			part.Glow = glow;
			part.Sky = float(light >> 4) / 15.0f;
			part.Lamp = float(light & 15) / 15.0f;
			out.push_back(part);
		};
		add(m_At, { 0.07f, 0.05f, 0.07f }, { 1.0f, 0.50f, 0.42f }, glm::mat3(1.0f), 0.3f);
		add(m_At + vec3(0.0f, 0.08f, 0.0f), { 0.04f, 0.05f, 0.04f }, { 1.0f, 0.92f, 0.76f }, glm::mat3(1.0f), 0.3f);
		// The line hangs between the hand and the float; tight when something pulls.
		constexpr int kPieces = 10;
		const float sag = Bites() ? 0.05f : 0.3f;
		const auto along = [&](float t) { return glm::mix(hand, m_At + vec3(0.0f, 0.12f, 0.0f), t) - vec3(0.0f, sag * 4.0f * t * (1.0f - t), 0.0f); };
		for (int i = 0; i < kPieces; ++i)
		{
			const vec3 a = along(float(i) / kPieces), b = along(float(i + 1) / kPieces);
			const glm::mat3 turn(glm::inverse(glm::lookAt(vec3(0.0f), b - a + vec3(1e-4f, 0.0f, 0.0f), vec3(0, 1, 0))));
			add((a + b) * 0.5f, { 0.006f, 0.006f, glm::length(b - a) * 0.5f }, { 0.96f, 0.90f, 0.80f }, turn, 0.2f);
		}
	}
}
