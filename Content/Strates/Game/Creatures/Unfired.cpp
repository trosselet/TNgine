#include "Bestiary.h"

#include <algorithm>
#include <cmath>

namespace Strates
{
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Skin, Slab, Lamp; };

		// The great one of the Kiln: a giant of raw clay that never was baked. It heats as it comes, and blows sink
		// in; white-hot, it bursts all around, and what is left of it is brittle until it has kneaded itself again.
		// Anything cold that hits it while it is hot cracks it at once, before the burst, and for longer. Half
		// gone, it also leaps.
		class Unfired final : public Walker
		{
		public:
			explicit Unfired(const Tiles& tiles) : Walker(kWhole, 1.8f, 3.1f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "coeur_four", dice.Range(5, 7) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }
			bool Fireproof() const override { return true; }

			void Strike(float strength, const vec3&) override
			{
				const bool brittle = m_State == State::Brittle;
				m_Vigour -= strength * (brittle ? 1.0f : 0.12f);
				m_Flash = brittle ? 1.0f : 0.15f;
			}

			void Met(const Shot& shot) override { if (shot.Chill > 0.0f && m_State == State::Heats && m_Heat > 0.30f) m_Quenched = true; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const bool brittle = m_State == State::Brittle;
				const float step = std::sin(Stride() * 3.2f), shake = m_Heat > 0.75f && !brittle ? 0.04f * std::sin(m_Age * 50.0f) : 0.0f, sag = brittle ? 0.22f : 0.0f, reach = m_State == State::Leaps ? 1.0f : 0.0f;
				const vec3 raw(0.62f, 0.52f, 0.56f), red(1.05f, 0.36f, 0.20f), white(1.25f, 0.95f, 0.62f), baked(0.72f, 0.38f, 0.30f);
				const vec3 clay = brittle ? baked : m_Heat < 0.5f ? glm::mix(raw, red, m_Heat * 2.0f) : glm::mix(red, white, m_Heat * 2.0f - 1.0f);
				const float glow = brittle ? 0.0f : m_Heat * 0.85f;
				const auto put = [&](std::uint16_t tile, vec3 at, vec3 half, vec3 color, vec3 angles, float lit)
				{
					BodyPart part = Part(tile, at + vec3(shake, -sag * at.y * 0.4f, 0.0f), half, color, angles);
					part.Glow = std::max(part.Glow, lit);
					out.push_back(part);
				};
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					put(m_Tiles.Skin, { 0.42f * s, 0.42f, 0.28f * step * s }, { 0.28f, 0.42f, 0.32f }, clay * 0.85f, vec3(0.0f), glow);
					put(m_Tiles.Skin, { 1.02f * s, 1.95f + 0.75f * reach, 0.15f }, { 0.24f, 0.52f, 0.26f }, clay * 0.95f, { 0.3f * step * s - 2.2f * reach, 0, 0.18f * s }, glow);
					put(m_Tiles.Skin, { 1.14f * s, 1.10f + 2.1f * reach, 0.25f - 0.25f * step * s }, { 0.32f, 0.42f, 0.34f }, clay, { 0.3f * step * s, 0, 0.08f * s }, glow);
				}
				put(m_Tiles.Skin, { 0, 1.05f, 0 }, { 0.68f, 0.34f, 0.50f }, clay * 0.92f, vec3(0.0f), glow);
				put(m_Tiles.Skin, { 0, 1.70f, 0.02f }, { 0.84f, 0.40f, 0.58f }, clay, { 0, 0.06f * step, 0 }, glow);
				put(m_Tiles.Skin, { 0, 2.28f, 0.0f }, { 0.92f, 0.26f, 0.54f }, clay * 1.05f, { 0, 0.10f * step, 0 }, glow);
				put(m_Tiles.Skin, { 0, 2.78f - 0.35f * sag, 0.16f }, { 0.38f, 0.32f, 0.36f }, clay * 1.05f, { brittle ? 0.5f : 0.0f, 0, 0 }, glow);
				for (int i = 0; i < 3; ++i)   // the marks of the fingers that made it
					put(m_Tiles.Slab, { -0.45f + 0.45f * float(i), 1.72f, 0.585f }, { 0.10f, 0.22f, 0.02f }, clay * 0.7f, { 0, 0, 0.25f }, 0.6f * glow);
				for (int side = -1; side <= 1; side += 2) put(m_Tiles.Lamp, { 0.15f * float(side), 2.84f - 0.35f * sag, 0.53f }, { 0.07f, brittle ? 0.02f : 0.08f, 0.02f }, { 1.0f, 0.80f, 0.42f }, vec3(0.0f), 1.0f);
				if (brittle)   // it shows through the cracks
					for (int i = 0; i < 8; ++i)
					{
						const float around = 0.785f * float(i) + 0.3f, beat = 0.6f + 0.4f * std::sin(m_Age * 8.0f + float(i));
						put(m_Tiles.Lamp, { 0.90f * std::sin(around), 1.25f + 0.17f * float(i), 0.62f * std::cos(around) }, { 0.05f, 0.24f, 0.05f }, vec3(1.0f, 0.62f, 0.22f) * beat, { 0, around, i % 2 ? 0.7f : -0.6f }, 1.0f);
					}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				m_Clock += dt;
				m_Bite -= dt;
				switch (m_State)
				{
				case State::Heats:
					Go(senses.Where, yaw, senses.Prey && flat > 2.0f && m_Heat < 0.85f ? 2.3f + 1.4f * (1.0f - Greatness()) : 0.0f, dt);
					if (senses.Prey) m_Heat = std::min(1.0f, m_Heat + dt / kHeats);
					if (senses.Prey && flat < 2.5f && std::abs(toward.y) < 2.5f && m_Bite <= 0.0f) { senses.Prey->Blow(m_Body.Position, 12.0f + 8.0f * m_Heat); m_Bite = 1.3f; }
					if (m_Quenched) { Crack(senses, kBrittle * 1.6f); break; }
					if (m_Heat >= 1.0f) { Burst(senses); Crack(senses, kBrittle); }
					break;
				case State::Leaps:
					if (m_Clock > 0.3f && m_Body.OnGround())
					{
						if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position);
						if (senses.Prey && flat < 4.0f && std::abs(toward.y) < 1.2f) senses.Prey->Blow(m_Body.Position, 18.0f);   // in the air, one does not feel it
						Become(State::Heats);
					}
					break;
				case State::Brittle:
					Go(senses.Where, yaw, 0.0f, dt);
					if (m_Clock < m_Rest) break;
					if (senses.Heard) senses.Heard(Sound::Rise, m_Body.Position);
					m_Heat = 0.0f;
					if (Greatness() > 0.55f || !senses.Prey || flat > 22.0f) { Become(State::Heats); break; }
					Become(State::Leaps);
					TurnTo(yaw, 100.0f, dt);
					m_Body.Velocity = vec3(std::sin(yaw) * std::min(flat * 0.85f, 14.0f), 12.5f, std::cos(yaw) * std::min(flat * 0.85f, 14.0f));
					break;
				}
			}

		private:
			enum class State { Heats, Leaps, Brittle };
			void Become(State state) { m_State = state; m_Clock = 0.0f; }

			void Crack(Senses& senses, float rest)
			{
				Become(State::Brittle);
				m_Rest = rest;
				m_Quenched = false;
				if (senses.Heard) senses.Heard(Sound::Shatter, m_Body.Position);
			}

			// Lumps all around, high enough to walk under when one is close; more of them as it weakens.
			void Burst(Senses& senses) const
			{
				if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position);
				if (!senses.Prey || !senses.Shoots) return;
				const int count = Greatness() < 0.5f ? 14 : 9;
				const Shot lump{ .Harm = 16.0f, .Color = { 1.0f, 0.62f, 0.24f }, .As = Shot::Look::Orb, .Weight = 11.0f, .Burst = 2.2f, .Size = 1.4f };
				const vec3 toward = senses.Player - m_Body.Position;
				const float yaw = std::atan2(toward.x, toward.z), far = glm::clamp(glm::length(glm::vec2(toward.x, toward.z)), 5.0f, 18.0f);
				const vec3 from = m_Body.Position + vec3(0.0f, 3.4f, 0.0f);
				for (int i = 0; i < count; ++i)
				{
					const float way = yaw + 6.2831853f * float(i) / float(count), time = 1.1f;
					senses.Shoots(from, { std::sin(way) * far / time, (toward.y - 3.0f) / time + 0.5f * lump.Weight * time, std::cos(way) * far / time }, lump);
				}
			}

			static constexpr float kWhole = 1100.0f, kHeats = 5.5f, kBrittle = 4.5f;
			Tiles m_Tiles;
			State m_State = State::Heats;
			float m_Clock = 0.0f, m_Heat = 0.0f, m_Rest = 0.0f, m_Bite = 1.0f;
			bool m_Quenched = false;
		};
	}

	void AddUnfired(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		kinds.push_back({ "cru", "The Unfired", 1, 1.8f, 3.1f, [](const Place&) { return false; }, [tiles] { return std::make_unique<Unfired>(tiles); }, 2, "cloche_four" });
	}
}
