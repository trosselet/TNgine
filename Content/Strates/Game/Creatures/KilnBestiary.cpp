#include "Bestiary.h"

#include <cmath>

namespace Strates
{
	using glm::vec3;

	namespace
	{
		struct Tiles { std::uint16_t Skin, Slab, Lamp; };

		// Those of the Kiln (Generation/KilnGenerator). The molten glass does nothing to them.

		// A round pot that got up one day. Its lid lifts when it is pleased; it likes coal.
		class Potling final : public Walker
		{
		public:
			explicit Potling(const Tiles& tiles) : Walker(16.0f, 0.8f, 0.95f), m_Tiles(tiles) {}
			bool Fireproof() const override { return true; }
			const char* Craves() const override { return "eclat_braisite"; }
			const char* Sheds() const override { return "eclat_cobalt"; }
			Drop Leaves(Random& dice) const override { return { "eclat_braisite", dice.Range(1, 3) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 clay(0.86f, 0.50f, 0.36f), glaze(0.30f, 0.50f, 0.92f);
				const float step = std::sin(Stride() * 6.0f), lift = 0.035f + 0.03f * std::sin(m_Age * 2.6f) + (m_Friend ? 0.04f : 0.0f);
				for (int side = -1; side <= 1; side += 2) out.push_back(Part(m_Tiles.Skin, { 0.16f * float(side), 0.09f, 0.11f * step * float(side) }, { 0.08f, 0.09f, 0.10f }, clay * 0.65f));
				for (int i = 0; i < 2; ++i) out.push_back(Part(m_Tiles.Skin, { 0, 0.44f, 0 }, { 0.36f, 0.24f, 0.26f }, clay * (1.0f + 0.08f * float(i)), { 0, 1.5708f * float(i), 0 }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.52f, 0 }, { 0.33f, 0.05f, 0.33f }, glaze, { 0, 0.785f, 0 }));
				BodyPart ember = Part(m_Tiles.Lamp, { 0, 0.71f, 0 }, { 0.22f, 0.035f, 0.22f }, { 1.0f, 0.60f, 0.24f });
				ember.Glow = 1.0f;
				out.push_back(ember);
				out.push_back(Part(m_Tiles.Skin, { 0, 0.74f + lift, 0 }, { 0.28f, 0.035f, 0.28f }, clay * 1.2f, { 0.05f * step, 0, 0.04f }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.82f + lift, 0 }, vec3(0.06f), glaze));
				for (int side = -1; side <= 1; side += 2) out.push_back(Part(m_Tiles.Skin, { 0.11f * float(side), 0.42f, 0.36f }, { 0.035f, 0.055f, 0.02f }, { 0.16f, 0.09f, 0.12f }));
			}

		private:
			Tiles m_Tiles;
		};

		// Splinters of blue glass that stand up together. Waits, then leaps at whoever comes near.
		class Glassling final : public Walker
		{
		public:
			explicit Glassling(const Tiles& tiles) : Walker(20.0f, 0.7f, 1.1f), m_Tiles(tiles) {}
			bool Fireproof() const override { return true; }
			Drop Leaves(Random& dice) const override { return dice.Chance(0.35f) ? Drop{ "eclat_cobalt", 1 } : Drop{ "eclat_luminelle", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float ready = m_Crouch > 0.0f ? 1.0f : 0.0f, step = std::sin(Stride() * 7.0f);
				for (int i = 0; i < 6; ++i)
				{
					const float around = float(i) * 1.0472f + 0.3f, lean = 0.35f + 0.25f * ready;
					BodyPart shard = Part(m_Tiles.Slab, { 0.17f * std::sin(around), 0.44f - 0.12f * ready + 0.05f * step * (i % 2 ? 1.0f : -1.0f), 0.17f * std::cos(around) }, { 0.055f, 0.36f + 0.05f * float(i % 3), 0.10f }, i % 2 ? vec3(0.34f, 0.58f, 1.05f) : vec3(0.56f, 0.86f, 1.10f), { lean, around, 0 });
					shard.Glow = 0.30f;
					out.push_back(shard);
				}
				BodyPart heart = Part(m_Tiles.Lamp, { 0, 0.62f - 0.12f * ready, 0 }, vec3(0.11f + 0.05f * ready), glm::mix(vec3(1.0f, 0.72f, 0.34f), vec3(1.0f, 0.34f, 0.18f), ready), { m_Age * 1.6f, m_Age, 0 });
				heart.Glow = 1.0f;
				out.push_back(heart);
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				m_Rest -= dt;
				if (!senses.Prey || flat > 17.0f || std::abs(toward.y) > 9.0f) { m_Crouch = 0.0f; Walker::Think(senses, dt); return; }
				if (m_Leaping)
				{
					if (flat < 1.4f && std::abs(toward.y) < 1.5f) { senses.Prey->Blow(m_Body.Position, 13.0f); m_Leaping = false; m_Rest = 1.6f; }
					else if (m_Body.OnGround() && m_Rest < 0.0f) { m_Leaping = false; m_Rest = 1.0f; }
					return;
				}
				if (m_Crouch > 0.0f)
				{
					Go(senses.Where, yaw, 0.0f, dt);
					if ((m_Crouch -= dt) > 0.0f) return;
					m_Body.Velocity = vec3(std::sin(yaw) * std::min(1.7f * flat + 2.0f, 11.0f), 7.5f, std::cos(yaw) * std::min(1.7f * flat + 2.0f, 11.0f));
					m_Leaping = true;
					m_Rest = 0.25f;
					if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position);
					return;
				}
				Go(senses.Where, yaw, m_Rest > 0.0f ? 0.0f : 3.4f, dt);
				if (flat < 5.5f && m_Rest <= 0.0f && m_Body.OnGround()) m_Crouch = 0.45f;
			}

		private:
			Tiles m_Tiles;
			bool m_Leaping = false;
			float m_Crouch = 0.0f, m_Rest = 0.5f;
		};

		// Keeps the fires. Slow, and hard to bring down; opens its door, and three lumps of glass come out in a fan.
		class Stoker final : public Walker
		{
		public:
			explicit Stoker(const Tiles& tiles) : Walker(52.0f, 1.2f, 2.1f), m_Tiles(tiles) { m_Pace = 0.8f; }
			bool Fireproof() const override { return true; }
			Drop Leaves(Random& dice) const override { return dice.Chance(0.30f) ? Drop{ "plaque_aurine", 1 } : Drop{ "ecaille_braise", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float door = Door(), step = std::sin(Stride() * 3.6f);
				const vec3 soot(0.36f, 0.27f, 0.32f), clay(0.80f, 0.44f, 0.32f);
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					out.push_back(Part(m_Tiles.Slab, { 0.28f * s, 0.24f, 0.16f * step * s }, { 0.17f, 0.24f, 0.20f }, soot * 0.8f));
					out.push_back(Part(m_Tiles.Slab, { 0.70f * s, 1.02f, 0.10f - 0.14f * step * s }, { 0.13f, 0.38f, 0.16f }, soot, { -0.25f * door, 0, 0.12f * s }));
					out.push_back(Part(m_Tiles.Skin, { (0.12f + 0.24f * door) * s, 0.98f, 0.47f }, { 0.13f, 0.24f, 0.03f }, clay * 0.8f, { 0, 0.9f * door * s, 0 }));   // its door
				}
				out.push_back(Part(m_Tiles.Skin, { 0, 1.02f, 0 }, { 0.56f, 0.54f, 0.42f }, clay));
				out.push_back(Part(m_Tiles.Slab, { 0, 1.60f, 0 }, { 0.60f, 0.07f, 0.46f }, soot));
				out.push_back(Part(m_Tiles.Slab, { 0.26f, 1.86f, -0.14f }, { 0.13f, 0.24f, 0.13f }, soot * 1.2f));
				BodyPart fire = Part(m_Tiles.Lamp, { 0, 0.98f, 0.415f }, { 0.25f, 0.23f, 0.02f }, { 1.0f, 0.50f + 0.3f * door, 0.18f });
				fire.Glow = 0.7f + 0.3f * door;
				out.push_back(fire);
				for (int side = -1; side <= 1; side += 2)
				{
					BodyPart eye = Part(m_Tiles.Lamp, { 0.20f * float(side), 1.42f, 0.43f }, { 0.07f, 0.035f, 0.02f }, { 1.0f, 0.80f, 0.40f });
					eye.Glow = 1.0f;
					out.push_back(eye);
				}
				for (int i = 0; i < 4; ++i)   // smoke, then sparks
				{
					const float rise = glm::fract(m_Age * 0.5f + float(i) * 0.25f);
					BodyPart puff = Part(m_Tiles.Lamp, { 0.26f + 0.08f * std::sin(m_Age * 2.0f + float(i) * 2.0f), 2.10f + 0.55f * rise, -0.14f }, vec3(0.07f * (1.0f - rise) + 0.01f), { 1.0f, 0.55f, 0.25f });
					puff.Glow = 1.0f;
					out.push_back(puff);
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				if (!senses.Prey || flat > 24.0f) { m_Opening = 0.0f; Walker::Think(senses, dt); return; }
				m_Until -= dt;
				if (flat < 1.9f && std::abs(toward.y) < 2.0f && (m_Bite -= dt) <= 0.0f) { senses.Prey->Blow(m_Body.Position, 14.0f); m_Bite = 1.4f; }
				if (m_Opening > 0.0f)
				{
					Go(senses.Where, yaw, 0.0f, dt);
					if ((m_Opening += dt) < kOpens) return;
					m_Opening = 0.0f;
					m_Until = 3.2f + senses.Dice.Unit();
					Spit(senses, yaw, flat, toward.y);
					return;
				}
				Go(senses.Where, yaw, flat > 6.0f ? 1.9f : 0.0f, dt);
				if (m_Until <= 0.0f && flat < 17.0f) m_Opening = 0.001f;
			}

		private:
			static constexpr float kOpens = 0.9f;
			float Door() const { return glm::clamp(m_Opening / kOpens * 1.6f, 0.0f, 1.0f); }

			void Spit(Senses& senses, float yaw, float flat, float up) const
			{
				if (!senses.Shoots) return;
				const Shot lump{ .Harm = 15.0f, .Color = { 1.0f, 0.56f, 0.20f }, .As = Shot::Look::Orb, .Weight = 12.0f, .Burst = 1.8f };
				const vec3 from = m_Body.Position + vec3(std::sin(yaw) * 0.7f, 1.0f, std::cos(yaw) * 0.7f);
				const float speed = 10.0f, time = std::max(flat - 0.7f, 1.0f) / speed;
				for (int i = -1; i <= 1; ++i)
				{
					const float way = yaw + 0.30f * float(i);
					senses.Shoots(from, { std::sin(way) * speed, (up - 0.4f) / time + 0.5f * lump.Weight * time, std::cos(way) * speed }, lump);
				}
				if (senses.Heard) senses.Heard(Sound::Throw, from);
			}

			Tiles m_Tiles;
			float m_Opening = 0.0f, m_Until = 1.0f, m_Bite = 0.0f;
		};
	}

	void AddKilnKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		const auto anywhere = [](const Place&) { return true; };
		kinds.push_back({ "potelin", "Potling", 5, 0.8f, 0.95f, anywhere, [tiles] { return std::make_unique<Potling>(tiles); }, 2 });
		kinds.push_back({ "verrin", "Glassling", 4, 0.7f, 1.1f, anywhere, [tiles] { return std::make_unique<Glassling>(tiles); }, 2, "", 0.7f });
		kinds.back().Hostile = true;
		kinds.push_back({ "chauffeur", "Stoker", 2, 1.2f, 2.1f, anywhere, [tiles] { return std::make_unique<Stoker>(tiles); }, 2, "", 0.4f });
		kinds.back().Hostile = true;
	}
}
