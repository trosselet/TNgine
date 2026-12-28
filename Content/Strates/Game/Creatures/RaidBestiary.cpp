#include "Bestiary.h"

#include <cmath>

namespace Strates
{
	using glm::vec3;

	namespace
	{
		struct Tiles { std::uint16_t Skin, Slab, Lamp; };

		// Those that come for the hearths (Session/Siege): straight at whom they are after, and around what stands in the way.
		class Raider : public Walker
		{
		public:
			using Walker::Walker;

		protected:
			virtual void Fight(Senses& senses, const vec3& toward, float flat, float yaw, float dt) = 0;

			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				if (!senses.Prey || flat > 48.0f) { Walker::Think(senses, dt); return; }
				if ((m_Around -= dt) > 0.0f) { Go(senses.Where, yaw + m_Side * 1.45f, 3.0f, dt); return; }
				if ((m_Look -= dt) <= 0.0f)   // held by a wall: to one side, then to the other
				{
					m_Look = 0.9f;
					if (flat > 2.6f && glm::length(m_Body.Position - m_Was) < 0.35f) { m_Around = 0.7f + 0.8f * senses.Dice.Unit(); m_Side = -m_Side; }
					m_Was = m_Body.Position;
				}
				Fight(senses, toward, flat, yaw, dt);
			}

		private:
			float m_Around = 0.0f, m_Side = 1.0f, m_Look = 1.5f;
			vec3 m_Was{ 0.0f };
		};

		// In packs. A heap of flat stones on two feet, that hammers with its two fists.
		class Rubbler final : public Raider
		{
		public:
			explicit Rubbler(const Tiles& tiles) : Raider(16.0f, 0.7f, 1.0f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.5f) ? Drop{ "eclat_ferrane", 1 } : Drop{ "eclat_braisite", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 stone(0.62f, 0.50f, 0.46f);
				const float step = std::sin(Stride() * 5.5f), lift = std::max(0.0f, m_Swing) / kSwing;
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					out.push_back(Part(m_Tiles.Slab, { 0.16f * s, 0.10f, 0.12f * step * s }, { 0.10f, 0.10f, 0.14f }, stone * 0.7f));
					out.push_back(Part(m_Tiles.Slab, { 0.40f * s, 0.46f + 0.42f * lift, 0.14f + 0.12f * lift - 0.08f * step * s }, { 0.10f, 0.13f, 0.13f }, stone * 1.25f, { -0.8f * lift, 0.0f, 0.2f * s }));
				}
				for (int i = 0; i < 3; ++i)
					out.push_back(Part(m_Tiles.Slab, { 0.03f * std::sin(m_Age * 3.0f + float(i) * 2.0f), 0.32f + 0.21f * float(i), 0 }, { 0.32f - 0.05f * float(i), 0.10f, 0.26f - 0.04f * float(i) }, stone * (1.0f + 0.1f * float(i)), { 0, 0.12f * float(i % 2), 0 }));
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 0.76f, 0.19f }, { 0.11f, 0.035f, 0.02f }, { 1.0f, 0.34f, 0.24f });
				eye.Glow = 1.0f;
				out.push_back(eye);
			}

		protected:
			void Fight(Senses& senses, const vec3& toward, float flat, float yaw, float dt) override
			{
				Go(senses.Where, yaw, flat > 1.05f ? 3.7f : 0.0f, dt);
				m_Swing -= dt;
				if (flat < 1.5f && std::abs(toward.y) < 1.6f && m_Swing <= -0.5f) { senses.Prey->Blow(m_Body.Position, 6.0f); m_Swing = kSwing; }
			}

		private:
			static constexpr float kSwing = 0.6f;
			Tiles m_Tiles;
			float m_Swing = 0.0f;
		};

		// Slow and heavy. A block behind a wedge: it lowers it, then runs straight ahead. Step aside.
		class Ramstone final : public Raider
		{
		public:
			explicit Ramstone(const Tiles& tiles) : Raider(46.0f, 1.2f, 1.3f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.35f) ? Drop{ "eclat_aurine", 1 } : Drop{ "eclat_ferrane", dice.Range(2, 4) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 stone(0.46f, 0.44f, 0.58f);
				const float step = std::sin(Stride() * 4.0f), low = m_Aim > 0.0f ? 1.0f - m_Aim / kAim : m_Run > 0.0f ? 1.0f : 0.0f;
				for (int i = 0; i < 4; ++i)
				{
					const float s = i & 1 ? 1.0f : -1.0f, f = i & 2 ? 1.0f : -1.0f;
					out.push_back(Part(m_Tiles.Slab, { 0.36f * s, 0.18f, 0.36f * f + 0.13f * step * s * f }, { 0.14f, 0.18f, 0.15f }, stone * 0.7f));
				}
				out.push_back(Part(m_Tiles.Slab, { 0, 0.68f, -0.08f }, { 0.54f, 0.34f, 0.56f }, stone));
				out.push_back(Part(m_Tiles.Slab, { 0, 1.10f, -0.16f }, { 0.42f, 0.10f, 0.42f }, stone * 1.2f));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.74f - 0.22f * low, 0.62f }, { 0.44f, 0.26f, 0.13f }, stone * 1.45f, { 0.5f * low, 0, 0 }));
				for (int side = -1; side <= 1; side += 2)
				{
					BodyPart eye = Part(m_Tiles.Lamp, { 0.26f * float(side), 1.02f, 0.46f }, { 0.07f, 0.04f, 0.05f }, glm::mix(vec3(1.0f, 0.72f, 0.36f), vec3(1.0f, 0.24f, 0.16f), low));
					eye.Glow = 1.0f;
					out.push_back(eye);
				}
			}

		protected:
			void Fight(Senses& senses, const vec3& toward, float flat, float yaw, float dt) override
			{
				m_Rest -= dt;
				if (m_Run > 0.0f)
				{
					m_Run -= dt;
					Go(senses.Where, m_Way, 8.5f, dt);
					if (flat < 1.9f && std::abs(toward.y) < 1.7f) { senses.Prey->Blow(m_Body.Position, 15.0f); if (senses.Heard) senses.Heard(Sound::Strike, m_Body.Position); m_Run = 0.0f; }
					if (m_Run <= 0.0f) m_Rest = 2.2f;
					return;
				}
				if (m_Aim > 0.0f)
				{
					Go(senses.Where, yaw, 0.0f, dt);
					if ((m_Aim -= dt) <= 0.0f) { m_Way = yaw; m_Run = 1.3f; if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position); }
					return;
				}
				Go(senses.Where, yaw, flat > 1.6f && m_Rest <= 0.0f ? 2.1f : 0.0f, dt);
				if (flat < 7.0f && m_Rest <= 0.0f) m_Aim = kAim;
			}

		private:
			static constexpr float kAim = 0.75f;
			Tiles m_Tiles;
			float m_Aim = 0.0f, m_Run = 0.0f, m_Rest = 0.0f, m_Way = 0.0f;
		};
	}

	void AddRaiders(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		const auto never = [](const Place&) { return false; };   // only called (Session/Siege)
		kinds.push_back({ "frappeur", "Rubbler", 0, 0.7f, 1.0f, never, [tiles] { return std::make_unique<Rubbler>(tiles); } });
		kinds.back().Hostile = true;
		kinds.push_back({ "belier", "Ramstone", 0, 1.2f, 1.3f, never, [tiles] { return std::make_unique<Ramstone>(tiles); } });
		kinds.back().Hostile = true;
	}
}
