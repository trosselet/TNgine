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

		struct Tiles { std::uint16_t Slab, Lamp; };

		// The great one of the falling nights: what is left of a star, in three rings of its own iron. It keeps
		// away and throws its light. Closed, blows slide off its rings; each of its great lights that is struck
		// back at it breaks one. With none left it falls to the ground for a while: that is when to strike.
		class WaningCrown final : public Creature
		{
		public:
			explicit WaningCrown(const Tiles& tiles) : Creature(kWhole, 2.4f, 2.4f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "eclat_couronne", dice.Range(6, 8) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }

			void Strike(float strength, const vec3&) override
			{
				m_Vigour -= strength * (m_Fallen > 0.0f ? 1.0f : 0.1f);
				m_Flash = m_Fallen > 0.0f ? 1.0f : 0.2f;
			}

			void Met(const Shot& shot) override
			{
				if (!shot.Returned || m_Fallen > 0.0f || m_Rings <= 0) return;
				m_Flash = 1.0f;
				m_Shaken = 0.6f;
				if (--m_Rings == 0) { m_Fallen = kDown; m_Gathering = 0.0f; }
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const bool down = m_Fallen > 0.0f;
				const float gather = m_Gathering / kGather, beat = 0.5f + 0.5f * std::sin(m_Age * (down ? 11.0f : 3.0f));
				const vec3 light = glm::mix(vec3(0.62f, 0.80f, 1.0f), vec3(1.0f, 0.96f, 0.84f), std::max(gather, down ? beat : 0.0f)), iron(0.40f, 0.44f, 0.68f);
				for (int i = 0; i < 2; ++i)   // the heart
				{
					BodyPart heart = Part(m_Tiles.Lamp, { 0, 1.2f, 0 }, vec3(0.40f + 0.05f * beat - 0.08f * float(i)), light, { m_Age * (0.7f + float(i)), m_Age * 0.9f, 0.785f * float(i) });
					heart.Glow = 1.0f;
					out.push_back(heart);
				}
				for (int ring = 0; ring < kRings; ++ring)
				{
					const bool whole = ring < m_Rings;
					const float wide = 0.85f + 0.30f * float(ring), tilt = down ? 0.0f : 0.5f * std::sin(m_Age * 0.6f + float(ring) * 2.1f) + 0.35f * float(ring - 1);
					const glm::mat3 lean = glm::mat3(glm::rotate(glm::mat4(1.0f), tilt, vec3(std::cos(float(ring) * 1.3f), 0.0f, std::sin(float(ring) * 1.3f))));
					for (int i = 0; i < 8; ++i)
					{
						if (!whole && i % 4) continue;   // broken: only two bits of it still follow
						const float around = float(i) * 0.7854f + m_Age * (ring % 2 ? -1.0f : 1.0f) * (0.6f + 1.8f * gather + 6.0f * m_Shaken);
						const vec3 at = lean * vec3(std::sin(around) * wide, 0.0f, std::cos(around) * wide);
						BodyPart piece = Part(m_Tiles.Slab, vec3(0.0f), { whole ? 0.24f + 0.09f * float(ring) : 0.10f, 0.09f, 0.10f }, iron * (1.0f + 0.18f * float((i + ring) % 3)));
						piece.Center = m_Body.Position + at + vec3(0.0f, down ? 0.2f + 0.12f * float(ring) : 1.2f, 0.0f);
						piece.Turn = lean * glm::mat3(glm::rotate(glm::mat4(1.0f), around, vec3(0, 1, 0)));
						piece.Glow = 0.25f;
						out.push_back(piece);
					}
				}
				if (m_Gathering > 0.0f)   // the light it is about to throw, over its head
				{
					BodyPart next = Part(m_Tiles.Lamp, { 0, 3.0f, 0 }, vec3(0.42f * gather), m_Next == Throwing::Great ? vec3(1.0f, 0.86f, 0.45f) : vec3(0.62f, 0.80f, 1.0f), { m_Age * 5.0f, m_Age * 4.0f, 0 });
					next.Glow = 1.0f;
					out.push_back(next);
				}
			}

		protected:
			float Gravity() const override { return m_Fallen > 0.0f ? 24.0f : 0.0f; }

			void Think(Senses& senses, float dt) override
			{
				m_Shaken = std::max(0.0f, m_Shaken - dt);
				vec3& velocity = m_Body.Velocity;
				if (m_Fallen > 0.0f)
				{
					velocity.x = velocity.z = 0.0f;
					if ((m_Fallen -= dt) > 0.0f) return;
					m_Rings = kRings;
					m_Until = 1.5f;
					if (senses.Heard) senses.Heard(Sound::Rise, m_Body.Position);
				}
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z));
				const vec3 way = flat > 0.01f ? vec3(toward.x, 0.0f, toward.z) / flat : vec3(0, 0, 1);
				TurnTo(std::atan2(toward.x, toward.z), 3.0f, dt);

				// Around whoever is there, a dozen blocks away and a little higher; still while its great light flies.
				m_Still = std::max(0.0f, m_Still - dt);
				if ((m_Turns -= dt) <= 0.0f) { m_Turns = 3.0f + 3.0f * senses.Dice.Unit(); m_Side = -m_Side; }
				const float strafe = m_Still > 0.0f || m_Gathering > 0.0f ? 0.0f : 3.4f;
				const vec3 wanted = way * glm::clamp((flat - 11.0f) * 0.9f, -4.5f, 4.5f) + vec3(-way.z, 0.0f, way.x) * (strafe * m_Side) + vec3(0.0f, glm::clamp((Over(senses) - m_Body.Position.y) * 1.5f, -4.0f, 4.0f), 0.0f);
				velocity += (wanted - velocity) * (1.0f - std::exp(-3.0f * dt));

				if (!senses.Prey || !senses.Shoots) { m_Gathering = 0.0f; return; }
				if (m_Gathering > 0.0f)
				{
					if ((m_Gathering += dt) >= kGather) { m_Gathering = 0.0f; Throw(senses, toward); }
					return;
				}
				if ((m_Until -= dt) > 0.0f || flat > 26.0f) return;
				// One great light for two handfuls of small ones.
				m_Next = m_Thrown % 3 == 0 ? Throwing::Great : m_Thrown % 3 == 1 ? Throwing::Fan : Greatness() < 0.5f ? Throwing::Wheel : Throwing::Fan;
				m_Gathering = 0.001f;
			}

		private:
			enum class Throwing { Great, Fan, Wheel };

			// Three blocks over the ground, or over whoever it fights when they stand higher.
			float Over(const Senses& senses) const
			{
				glm::ivec3 at = BlockAt(m_Body.Position);
				for (int i = 0; i < 12 && !senses.Where.TraitsAt(at - glm::ivec3(0, 1, 0)).Solid; ++i) --at.y;
				return std::max(float(at.y), std::min(senses.Player.y, float(at.y) + 6.0f)) + 2.2f;
			}

			void Throw(Senses& senses, const vec3& toward)
			{
				++m_Thrown;
				m_Until = 0.7f + 0.8f * Greatness();
				const vec3 hand = m_Body.Position + vec3(0.0f, 3.0f, 0.0f), aim = glm::normalize(toward + vec3(0.0f, 1.1f - 3.0f, 0.0f));
				const auto shoot = [&](const vec3& direction, const Shot& shot) { senses.Shoots(hand, direction * shot.Speed, shot); };
				if (senses.Heard) senses.Heard(Sound::Throw, hand);
				if (m_Next == Throwing::Great)
				{
					m_Still = 2.6f;
					shoot(aim, { .Harm = 20.0f, .Speed = 11.0f, .Color = { 1.0f, 0.86f, 0.45f }, .As = Shot::Look::Orb, .Weight = 0.0f, .Size = 1.7f });
					return;
				}
				const bool wheel = m_Next == Throwing::Wheel;
				const int count = wheel ? 12 : 5;
				for (int i = 0; i < count; ++i)
				{
					const float turn = wheel ? 6.2831853f * float(i) / float(count) : (float(i) - 2.0f) * 0.20f;
					shoot(glm::mat3(glm::rotate(glm::mat4(1.0f), turn, vec3(0, 1, 0))) * aim, { .Harm = 8.0f, .Speed = 13.0f, .Color = { 0.62f, 0.80f, 1.0f }, .As = Shot::Look::Orb, .Weight = 0.0f });
				}
			}

			static constexpr int kRings = 3;
			static constexpr float kWhole = 480.0f, kDown = 6.5f, kGather = 0.8f;
			Tiles m_Tiles;
			int m_Rings = kRings, m_Thrown = 0;
			Throwing m_Next = Throwing::Great;
			float m_Fallen = 0.0f, m_Gathering = 0.0f, m_Until = 2.0f, m_Still = 0.0f, m_Shaken = 0.0f, m_Turns = 4.0f, m_Side = 1.0f;
		};
	}

	void AddWaningCrown(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("dalle"), set.Index("lueur") };
		kinds.push_back({ "couronne", "The Waning Crown", 1, 2.4f, 2.4f, [](const Place&) { return false; }, [tiles] { return std::make_unique<WaningCrown>(tiles); }, 0, "cloche_etoile" });
	}
}
