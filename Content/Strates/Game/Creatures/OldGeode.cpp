#include "Bestiary.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates
{
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Slab, Shell, Lamp; };

		// The great one of the rooms under the ground: a stone as tall as a house door, shut on its crystals. It takes
		// its time to aim, then rolls straight ahead. Shut, blows do nearly nothing; whoever has it run into a
		// wall sees it split open for a while: that is when to strike.
		class OldGeode final : public Creature
		{
		public:
			explicit OldGeode(const Tiles& tiles) : Creature(kWhole, 2.2f, 2.2f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "noyau_geode", dice.Range(5, 7) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }

			void Strike(float strength, const vec3&) override
			{
				const bool open = m_State == State::Open;
				m_Vigour -= strength * (open ? 1.0f : 0.08f);
				m_Flash = open ? 1.0f : 0.15f;
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 stone(0.50f, 0.45f, 0.62f), blue(0.52f, 0.84f, 1.0f), violet(0.78f, 0.60f, 1.0f);
				const float beat = 0.5f + 0.5f * std::sin(m_Age * (m_State == State::Open ? 9.0f : 2.5f)), shake = m_State == State::Aims ? 0.05f * std::sin(m_Age * 45.0f) * m_Clock / kAim : 0.0f;
				const glm::mat3 facing = glm::mat3(glm::rotate(glm::mat4(1.0f), Yaw, vec3(0, 1, 0)));
				const glm::mat3 rolled = facing * glm::mat3(glm::rotate(glm::mat4(1.0f), m_Roll, vec3(1, 0, 0)));
				const vec3 middle = m_Body.Position + vec3(shake, 1.1f, 0.0f);
				const auto put = [&](std::uint16_t tile, const vec3& at, const vec3& half, const vec3& color, const glm::mat3& own, float glow)
				{
					BodyPart part = Part(tile, vec3(0.0f), half, color);
					part.Center = middle + rolled * at;
					part.Turn = rolled * own;
					part.Glow = std::max(part.Glow, glow);
					out.push_back(part);
				};
				for (const float side : { -1.0f, 1.0f })   // two half shells, their mouths facing each other
				{
					const glm::mat3 ajar = glm::mat3(glm::rotate(glm::mat4(1.0f), side * -0.45f * m_Split, vec3(0, 1, 0)));
					const vec3 aside(side * 0.55f * m_Split, 0.0f, 0.0f);
					const vec3 plates[4][2] = { { { 0.28f, 0, 0 }, { 0.28f, 0.98f, 0.62f } }, { { 0.28f, 0, 0 }, { 0.28f, 0.62f, 0.98f } }, { { 0.42f, 0, 0 }, { 0.42f, 0.78f, 0.78f } }, { { 0.92f, 0, 0 }, { 0.10f, 0.50f, 0.50f } } };
					for (int i = 0; i < 4; ++i) put(m_Tiles.Slab, aside + ajar * vec3(side * plates[i][0].x, 0, 0), plates[i][1] * (1.0f - 0.004f * float(i)), stone * (0.86f + 0.09f * float(i)), ajar, 0.0f);
					for (int i = 0; i < 5; ++i)   // points that come through the stone
					{
						const float around = 1.2566f * float(i) + (side > 0.0f ? 0.6f : 0.0f);
						const vec3 way(side * 0.35f, std::sin(around), std::cos(around));
						put(m_Tiles.Shell, aside + ajar * (way * 0.94f), { 0.09f, 0.20f, 0.09f }, i % 2 ? violet : blue, ajar * glm::mat3(glm::rotate(glm::mat4(1.0f), 1.5708f - around, vec3(1, 0, 0))), 0.5f + 0.3f * beat);
					}
				}
				if (m_Split > 0.02f)   // its heart
					for (int i = 0; i < 3; ++i) put(m_Tiles.Lamp, vec3(0.0f), vec3(0.34f + 0.05f * beat - 0.05f * float(i)) * std::min(1.0f, m_Split * 1.5f), i == 1 ? violet : blue, glm::mat3(glm::rotate(glm::mat4(1.0f), m_Age * (1.0f + float(i)), glm::normalize(vec3(1, i, 2 - i)))), 1.0f);
				if (m_State == State::Aims)   // two eyes, narrower and narrower
					for (const float side : { -1.0f, 1.0f })
					{
						BodyPart eye = Part(m_Tiles.Lamp, { side * 0.34f, 1.35f, 1.02f }, { 0.13f, 0.09f - 0.05f * m_Clock / kAim, 0.05f }, { 1.0f, 0.52f, 0.36f }, { 0, 0, side * 0.3f });
						eye.Glow = 1.0f;
						out.push_back(eye);
					}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				vec3& velocity = m_Body.Velocity;
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z));
				m_Split += ((m_State == State::Open ? 1.0f : 0.0f) - m_Split) * (1.0f - std::exp(-9.0f * dt));
				m_Clock += dt;
				switch (m_State)
				{
				case State::Aims:
					velocity.x = velocity.z = 0.0f;
					m_Roll = 0.0f;
					TurnTo(std::atan2(toward.x, toward.z), 5.0f, dt);
					if (!senses.Prey) m_Clock = std::min(m_Clock, 0.2f);
					if (m_Clock >= kAim * (0.65f + 0.35f * Greatness()) && flat < 40.0f) { Become(State::Rolls); m_Hit = false; if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position); }
					break;
				case State::Rolls:
				{
					const float speed = std::min(1.0f, m_Clock * 3.5f) * (9.5f + 4.0f * (1.0f - Greatness()));
					const vec3 way(std::sin(Yaw), 0.0f, std::cos(Yaw));
					// Stopped by something: a step is taken with a hop, a wall splits it.
					m_Hop -= dt;
					if (m_Clock > 0.35f && m_Hop <= 0.0f && glm::dot(velocity, way) < 0.7f * m_Last)
					{
						if (m_Body.OnGround() && !m_Body.Overlaps(senses.Where, m_Body.Position + way * 0.45f + vec3(0.0f, 1.05f, 0.0f))) { velocity.y = 8.0f; m_Hop = 0.45f; }
						else { Crash(senses); break; }
					}
					velocity.x = way.x * speed;
					velocity.z = way.z * speed;
					m_Last = speed;
					m_Roll += speed * dt / 1.1f;
					if (senses.Prey && !m_Hit && flat < 1.75f && std::abs(toward.y) < 2.3f) { senses.Prey->Blow(m_Body.Position, 17.0f); m_Hit = true; }
					if (m_Clock > 2.6f)
					{
						if (++m_Missed < 4) Become(State::Aims);
						else { m_Missed = 0; m_Rest = kOpen * 0.6f; Become(State::Open); }   // out of breath
					}
					break;
				}
				case State::Open:
					velocity.x = velocity.z = 0.0f;
					if (m_Clock >= m_Rest) { Become(State::Aims); if (senses.Heard) senses.Heard(Sound::Rise, m_Body.Position); }
					break;
				}
			}

		private:
			enum class State { Aims, Rolls, Open };
			void Become(State state) { m_State = state; m_Clock = 0.0f; m_Last = 0.0f; }

			void Crash(Senses& senses)
			{
				m_Missed = 0;
				m_Rest = kOpen;
				Become(State::Open);
				m_Body.Velocity = vec3(0.0f);
				if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position);
				if (senses.Heard) senses.Heard(Sound::Shatter, m_Body.Position);
				const vec3 from = m_Body.Position + vec3(0.0f, 1.3f, 0.0f);
				const vec3 aim = glm::normalize(senses.Player + vec3(0.0f, 1.0f, 0.0f) - from + vec3(1e-3f));
				if (senses.Prey && senses.Shoots)   // splinters fly, a gap between each
					for (int i = -3; i <= 3; ++i)
					{
						const Shot shot{ .Harm = 6.0f, .Speed = 12.0f, .Color = { 0.56f, 0.82f, 1.0f }, .As = Shot::Look::Orb, .Weight = 0.0f, .Size = 0.7f };
						senses.Shoots(from, glm::mat3(glm::rotate(glm::mat4(1.0f), 0.32f * float(i), vec3(0, 1, 0))) * aim * shot.Speed, shot);
					}
				// Half gone, what hangs above comes loose too.
				if (Greatness() < 0.5f && senses.Calls && (m_Shaken = !m_Shaken))
					for (const float side : { -2.5f, 2.5f }) senses.Calls->push_back({ "croc_goutte", senses.Player + vec3(side, 3.0f, 0.0f) });
			}

			static constexpr float kWhole = 560.0f, kAim = 1.2f, kOpen = 5.5f;
			Tiles m_Tiles;
			State m_State = State::Aims;
			float m_Clock = 0.0f, m_Rest = kOpen, m_Roll = 0.0f, m_Split = 0.0f, m_Hop = 0.0f, m_Last = 0.0f;
			int m_Missed = 0;
			bool m_Hit = false, m_Shaken = false;
		};
	}

	void AddOldGeode(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("dalle"), set.Index("ecaille"), set.Index("lueur") };
		kinds.push_back({ "vieille_geode", "The Old Geode", 1, 2.2f, 2.2f, [](const Place&) { return false; }, [tiles] { return std::make_unique<OldGeode>(tiles); }, 0, "cloche_creuse" });
	}
}
