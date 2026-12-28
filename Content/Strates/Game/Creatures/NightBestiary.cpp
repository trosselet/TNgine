#include "Bestiary.h"

#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	using glm::vec3;

	namespace
	{
		struct Tiles { std::uint16_t Skin, Slab, Lamp; };

		// Hunts in the open once it is dark. It finds one from afar, goes round, crouches (its eyes flare: that is the
		// time to step aside), then leaps. Lamps keep it out, and the morning undoes it.
		class Duskrunner final : public Walker
		{
		public:
			explicit Duskrunner(const Tiles& tiles) : Walker(18.0f, 0.8f, 0.9f), m_Tiles(tiles) { m_Pace = 1.6f; }
			Drop Leaves(Random& dice) const override { return { "feuillet", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float low = m_Crouch > 0.0f ? 0.13f : 0.0f, step = Stride() * 5.0f, flare = m_Crouch > 0.0f ? 1.0f : 0.0f;
				const vec3 hide(0.30f, 0.27f, 0.42f), back(0.46f, 0.38f, 0.56f);
				for (int leg = 0; leg < 4; ++leg)
				{
					const float side = leg % 2 ? 1.0f : -1.0f, front = leg < 2 ? 1.0f : -1.0f, swing = 0.12f * std::sin(step + (leg == 0 || leg == 3 ? 0.0f : 3.14159f));
					out.push_back(Part(m_Tiles.Skin, { 0.20f * side, 0.22f - 0.5f * low, 0.30f * front + swing }, { 0.055f, 0.22f - 0.5f * low, 0.07f }, hide * 0.75f));
				}
				// Three plates, each a little over the one behind it.
				for (int i = 0; i < 3; ++i)
				{
					const float at = -0.32f + 0.30f * float(i);
					out.push_back(Part(m_Tiles.Slab, { 0, 0.50f - low + 0.05f * float(i) + 0.015f * std::sin(m_Age * 3.0f + float(i)), at }, { 0.25f + 0.02f * float(i), 0.12f, 0.20f }, i % 2 ? back : hide, { -0.16f, 0, 0 }));
				}
				out.push_back(Part(m_Tiles.Slab, { 0, 0.66f - 1.4f * low, 0.60f }, { 0.17f, 0.10f, 0.22f }, back, { 0.10f, 0, 0 }));
				out.push_back(Part(m_Tiles.Skin, { 0, 0.55f - 1.4f * low, 0.62f }, { 0.12f, 0.035f, 0.18f }, hide * 0.6f, { 0.10f + 0.35f * flare, 0, 0 }));   // its jaw
				for (int i = 0; i < 3; ++i) out.push_back(Part(m_Tiles.Skin, { 0.10f * std::sin(m_Age * 2.2f + float(i) * 0.8f) * float(i), 0.52f - low + 0.07f * float(i), -0.60f - 0.17f * float(i) }, { 0.05f - 0.012f * float(i), 0.04f, 0.11f }, hide));
				for (int side = -1; side <= 1; side += 2)
				{
					BodyPart eye = Part(m_Tiles.Lamp, { 0.10f * float(side), 0.69f - 1.4f * low, 0.82f }, vec3(0.045f, 0.022f, 0.012f) * (1.0f + 0.7f * flare), glm::mix(vec3(0.62f, 0.90f, 0.72f), vec3(1.0f, 0.42f, 0.20f), flare));
					eye.Glow = 1.0f;
					out.push_back(eye);
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const std::uint8_t light = senses.Where.GetLight(BlockAt(m_Body.Position + vec3(0.0f, 0.6f, 0.0f)));
				if (senses.Night < 0.25f && (light >> 4) > 8) m_Vigour -= dt * 2.5f;
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				m_Rest -= dt;
				if (m_Leaping)
				{
					if (senses.Prey && flat < 1.3f && std::abs(toward.y) < 1.5f) { senses.Prey->Blow(m_Body.Position, kBite); if (senses.Heard) senses.Heard(Sound::Strike, m_Body.Position); m_Leaping = false; m_Rest = 2.4f; }
					else if (m_Body.OnGround() && m_Rest < 0.0f) { m_Leaping = false; m_Rest = 1.6f; }
					return;
				}
				if ((light & 15) > 8) { m_Crouch = 0.0f; m_Rest = 1.0f; Go(senses.Where, yaw + 3.14159f, 3.4f, dt); return; }   // too bright
				if (!senses.Prey || senses.Night < 0.25f || flat > kScent || std::abs(toward.y) > 14.0f) { m_Crouch = 0.0f; Walker::Think(senses, dt); return; }
				if (m_Crouch > 0.0f)
				{
					Go(senses.Where, yaw, 0.0f, dt);
					if ((m_Crouch -= dt) > 0.0f) return;
					const float speed = std::min(1.7f * flat + 2.0f, 10.5f);
					m_Body.Velocity = vec3(std::sin(yaw) * speed, 6.5f, std::cos(yaw) * speed);
					m_Leaping = true;
					m_Rest = 0.25f;
					if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position);
					return;
				}
				if (flat > kRing + 2.0f) { Go(senses.Where, yaw, flat > 16.0f ? 3.0f : 4.2f, dt); m_Rest = std::max(m_Rest, 0.5f); return; }
				if (m_Rest <= 0.0f && m_Body.OnGround() && flat < kRing + 1.0f) { m_Crouch = 0.55f; m_Way = senses.Dice.Chance(0.5f) ? 1.0f : -1.0f; return; }
				// Around, a little closer or a little further to stay on its ring.
				Go(senses.Where, yaw + m_Way * (1.57f + 0.35f * (kRing - flat)), 3.0f, dt);
			}

		private:
			static constexpr float kBite = 7.0f, kScent = 42.0f, kRing = 4.5f;
			Tiles m_Tiles;
			bool m_Leaping = false;
			float m_Crouch = 0.0f, m_Rest = 1.0f, m_Way = 1.0f;
		};
	}

	void AddNightKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		kinds.push_back({ "coureur", "Duskrunner", 2, 0.8f, 0.9f, [](const Place& p) { return p.Sky > 0.5f && p.Night > 0.8f && p.Lamp < 0.2f; }, [tiles] { return std::make_unique<Duskrunner>(tiles); } });
		kinds.back().Hostile = true;
	}
}
