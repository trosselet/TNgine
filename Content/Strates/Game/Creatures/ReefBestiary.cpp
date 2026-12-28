#include "Bestiary.h"

#include <algorithm>
#include <array>

#include "Swimmer.h"

namespace Strates
{
	// Those of the reefs and of the bottom.
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Skin, Shell, Slab, Lamp; };

		// Sparks no longer than a finger, always many. They turn all at once.
		class Glint final : public Swimmer
		{
		public:
			Glint(const Tiles& tiles, std::shared_ptr<School> school, int turn) : Swimmer(2.0f, 0.25f, 0.25f), m_Tiles(tiles), m_School(std::move(school)), m_Turn(float(turn)) {}
			Drop Leaves(Random&) const override { return { "nageoire", 1 }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float tail = 0.5f * std::sin(m_Age * 14.0f + m_Turn);
				BodyPart body = Part(m_Tiles.Shell, { 0, 0.12f, 0.03f }, { 0.03f, 0.055f, 0.11f }, { 0.42f, 0.86f, 1.0f });
				body.Glow = 0.35f;
				out.push_back(body);
				out.push_back(Part(m_Tiles.Shell, { -0.05f * tail, 0.12f, -0.13f }, { 0.012f, 0.06f, 0.05f }, { 1.0f, 0.80f, 0.42f }, { 0, tail, 0 }));
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				m_School->Advance(senses.Dice, dt * 0.35f);
				const vec3 away = m_Body.Position - senses.Player;
				const float yaw = m_School->Heading + 0.25f * std::sin(m_Turn * 1.9f + m_Age * 1.3f);
				vec3 wanted(std::sin(yaw) * 2.3f, m_School->Rise * 0.5f + 0.3f * std::sin(m_Age * 1.7f + m_Turn), std::cos(yaw) * 2.3f);
				if (glm::length(away) < 2.6f) wanted = glm::normalize(away + vec3(1e-3f)) * 5.2f;
				if (!Swim(senses.Where, wanted, 6.0f, dt)) m_School->Heading += 1.2f * dt;
			}

		private:
			Tiles m_Tiles;
			std::shared_ptr<School> m_School;
			float m_Turn;
		};

		// Carries a small garden on its back. Struck, it shuts itself in and hardly feels anything.
		class Mossback final : public Swimmer
		{
		public:
			explicit Mossback(const Tiles& tiles) : Swimmer(34.0f, 1.2f, 0.7f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.3f) ? Drop{ "perle", 1 } : Drop{ "algue", dice.Range(3, 5) }; }

			const char* Craves() const override { return "herbe_mer"; }
			const char* Sheds() const override { return "algue"; }
			float Saddle() const override { return 0.70f; }

			void Strike(float strength, const vec3& from) override
			{
				Swimmer::Strike(m_Shut > 0.0f ? strength * 0.25f : strength, from);
				m_Shut = 4.0f;
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 shell(0.50f, 0.40f, 0.34f), skin(0.56f, 0.74f, 0.58f), moss(0.36f, 0.66f, 0.42f);
				const float in = std::min(1.0f, m_Shut), reach = 1.0f - 0.8f * in;
				out.push_back(Part(m_Tiles.Slab, { 0, 0.26f, 0 }, { 0.50f, 0.10f, 0.60f }, skin * 0.8f));
				out.push_back(Part(m_Tiles.Shell, { 0, 0.42f, 0 }, { 0.56f, 0.09f, 0.66f }, shell));
				out.push_back(Part(m_Tiles.Shell, { 0, 0.57f, -0.02f }, { 0.40f, 0.08f, 0.48f }, shell * 1.15f));
				for (int i = 0; i < 5; ++i)
				{
					const float sway = 0.18f * std::sin(m_Age * 1.3f + float(i));
					out.push_back(Part(m_Tiles.Skin, { -0.26f + 0.13f * float(i), 0.74f, 0.26f - 0.23f * float((i * 2) % 3) }, { 0.025f, 0.12f + 0.03f * float(i % 3), 0.025f }, i == 2 ? vec3(0.96f, 0.56f, 0.60f) : moss, { sway, 0, sway }));
				}
				out.push_back(Part(m_Tiles.Skin, { 0, 0.32f, 0.52f + 0.30f * reach }, { 0.14f, 0.12f, 0.18f }, skin));
				for (const float side : { -1.0f, 1.0f })
				{
					const float row = 0.45f * std::sin(m_Age * 2.4f) * reach;
					out.push_back(Part(m_Tiles.Lamp, { side * 0.145f, 0.37f, 0.60f + 0.30f * reach }, vec3(0.022f), { 0.10f, 0.10f, 0.16f }));
					out.push_back(Part(m_Tiles.Skin, { side * (0.48f + 0.28f * reach), 0.26f + 0.12f * row, 0.34f }, { 0.28f, 0.035f, 0.13f }, skin, { 0, side * 0.35f, side * row }));
					out.push_back(Part(m_Tiles.Skin, { side * (0.40f + 0.16f * reach), 0.25f, -0.52f }, { 0.17f, 0.03f, 0.10f }, skin, { 0, side * -0.5f, side * -0.6f * row }));
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				m_Shut = std::max(0.0f, m_Shut - dt);
				if (Attend(senses, dt)) return;
				if (m_Shut > 0.0f) { Swim(senses.Where, { 0.0f, -0.9f, 0.0f }, 3.0f, dt); return; }
				if ((m_Until -= dt) <= 0.0f) { m_Until = 6.0f + 6.0f * senses.Dice.Unit(); m_Heading += 2.0f * (senses.Dice.Unit() - 0.5f); m_Rise = 0.6f * (senses.Dice.Unit() - 0.55f); }
				if (!Swim(senses.Where, { std::sin(m_Heading) * 0.9f, m_Rise, std::cos(m_Heading) * 0.9f }, 1.2f, dt)) m_Heading += 1.2f * dt;
			}

		private:
			Tiles m_Tiles;
			float m_Until = 0.0f, m_Heading = 0.0f, m_Rise = 0.0f, m_Shut = 0.0f;
		};

		// Goes sideways on the bottom, its claws up at whoever comes near. Pinches only who struck it.
		class Sidler final : public Swimmer
		{
		public:
			explicit Sidler(const Tiles& tiles) : Swimmer(12.0f, 0.7f, 0.45f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.5f) ? Drop{ "corallin", dice.Range(1, 2) } : Drop{ "dent_mer", 1 }; }
			void Strike(float strength, const vec3& from) override { Swimmer::Strike(strength, from); m_Angry = 8.0f; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 shell = glm::mix(vec3(0.92f, 0.46f, 0.36f), vec3(1.0f, 0.26f, 0.22f), m_Angry > 0.0f ? 1.0f : 0.0f), pale(1.0f, 0.82f, 0.66f);
				out.push_back(Part(m_Tiles.Shell, { 0, 0.24f, 0 }, { 0.30f, 0.09f, 0.22f }, shell));
				out.push_back(Part(m_Tiles.Shell, { 0, 0.35f, -0.02f }, { 0.20f, 0.03f, 0.15f }, shell * 1.15f));
				for (const float side : { -1.0f, 1.0f })
				{
					for (int i = 0; i < 3; ++i)
					{
						const float step = std::sin(m_Steps * 9.0f + 2.1f * float(i) + side);
						out.push_back(Part(m_Tiles.Skin, { side * 0.40f, 0.12f + 0.03f * std::max(0.0f, step), 0.12f - 0.13f * float(i) }, { 0.13f, 0.022f, 0.025f }, shell * 0.8f, { 0, 0.2f * step, side * -0.65f }));
					}
					const float up = 0.16f * m_Raised, snap = 0.3f + 0.3f * m_Raised * std::sin(m_Age * 7.0f + side);
					out.push_back(Part(m_Tiles.Shell, { side * 0.33f, 0.26f + up, 0.30f }, { 0.08f, 0.06f, 0.10f }, shell * 1.1f));
					out.push_back(Part(m_Tiles.Shell, { side * 0.33f, 0.31f + up, 0.45f }, { 0.055f, 0.022f, 0.09f }, pale, { -snap, 0, 0 }));
					out.push_back(Part(m_Tiles.Shell, { side * 0.33f, 0.23f + up, 0.45f }, { 0.045f, 0.018f, 0.08f }, pale, { snap * 0.5f, 0, 0 }));
					out.push_back(Part(m_Tiles.Lamp, { side * 0.09f, 0.42f, 0.17f }, { 0.022f, 0.06f, 0.022f }, { 0.12f, 0.10f, 0.18f }));
				}
			}

		protected:
			float Gravity() const override { return m_Body.InFluid() ? 9.0f : 24.0f; }   // walks on the bottom
			bool Floats() const override { return false; }

			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(toward);
				const bool near = distance < 5.0f, fights = (m_Angry -= dt) > 0.0f && Hunts(senses);
				m_Raised += ((near || fights ? 1.0f : 0.0f) - m_Raised) * (1.0f - std::exp(-6.0f * dt));
				m_Pinch -= dt;
				if ((m_Until -= dt) <= 0.0f) { m_Until = 1.0f + 2.5f * senses.Dice.Unit(); m_Way = senses.Dice.Chance(0.4f) ? 0.0f : senses.Dice.Chance(0.5f) ? 1.0f : -1.0f; if (!near) m_Facing += 1.5f * (senses.Dice.Unit() - 0.5f); }
				if (near || fights) m_Facing = std::atan2(toward.x, toward.z);
				TurnTo(m_Facing, 4.0f, dt);
				vec3 wanted = vec3(std::cos(Yaw), 0.0f, -std::sin(Yaw)) * (m_Way * 1.3f);
				if (fights) wanted = vec3(std::sin(m_Facing), 0.0f, std::cos(m_Facing)) * (distance > 0.9f ? 3.0f : 0.0f);
				if (fights && distance < 1.3f && m_Pinch <= 0.0f) { senses.Prey->Blow(m_Body.Position, 5.0f); m_Pinch = 1.3f; }
				Crawl(senses.Where, wanted, dt);
			}

		private:
			void Crawl(const World& world, vec3 wanted, float dt)
			{
				if (glm::length(wanted) > 0.1f && m_Body.InFluid())
				{
					const vec3 next = m_Body.Position + glm::normalize(wanted) * (m_Body.Width * 0.5f + 0.3f) + vec3(0.0f, 0.2f, 0.0f);
					if (!Wet(world, next))
					{
						if (Wet(world, next + vec3(0.0f, 1.0f, 0.0f)) && m_Body.OnGround()) m_Body.Velocity.y = 5.0f;   // over a step
						else if (m_Body.OnGround()) { m_Way = -m_Way; wanted = vec3(0.0f); }
					}
				}
				const float grip = 1.0f - std::exp(-8.0f * dt);
				m_Body.Velocity.x += (wanted.x - m_Body.Velocity.x) * grip;
				m_Body.Velocity.z += (wanted.z - m_Body.Velocity.z) * grip;
				m_Steps += glm::length(glm::vec2(m_Body.Velocity.x, m_Body.Velocity.z)) * dt;
			}

			Tiles m_Tiles;
			float m_Until = 0.0f, m_Way = 0.0f, m_Facing = 0.0f, m_Angry = 0.0f, m_Raised = 0.0f, m_Pinch = 0.0f, m_Steps = 0.0f;
		};

		// As long as three people. Its body goes where its head went. It circles before it bites.
		class Longcoil final : public Swimmer
		{
		public:
			explicit Longcoil(const Tiles& tiles) : Swimmer(38.0f, 0.6f, 0.55f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.6f) ? Drop{ "dent_mer", dice.Range(2, 3) } : Drop{ "nageoire", 3 }; }
			const char* Craves() const override { return "perle"; }
			const char* Sheds() const override { return "dent_mer"; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 back(0.24f, 0.50f, 0.52f), band(0.94f, 0.78f, 0.44f);
				out.push_back(Part(m_Tiles.Skin, { 0, 0.32f, 0.14f }, { 0.17f, 0.10f, 0.26f }, back * 1.2f, { -0.35f * m_Gape, 0, 0 }));
				out.push_back(Part(m_Tiles.Skin, { 0, 0.18f, 0.14f }, { 0.14f, 0.05f, 0.24f }, back * 0.9f, { 0.45f * m_Gape, 0, 0 }));
				for (const float side : { -1.0f, 1.0f })
				{
					BodyPart eye = Part(m_Tiles.Lamp, { side * 0.17f, 0.36f, 0.22f }, vec3(0.032f), { 1.0f, 0.90f, 0.44f });
					eye.Glow = 0.9f;
					out.push_back(eye);
				}
				if (!m_Laid) return;
				vec3 before = m_Body.Position;
				for (int i = 0; i < kRings; ++i)
				{
					const vec3 at = m_Rings[std::size_t(i)], along = before - at;
					const float thick = 0.17f * (1.0f - 0.075f * float(i));
					BodyPart ring = Part(m_Tiles.Skin, vec3(0.0f), { thick * 0.8f, thick, kGap * 0.58f }, i % 3 == 1 ? band : back, { 0, 0, 0 });
					ring.Center = (at + before) * 0.5f + vec3(0.0f, 0.26f, 0.0f);
					ring.Turn = Facing(along);
					out.push_back(ring);
					before = at;
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				if (Attend(senses, dt)) { m_Dart = 0.0f; m_Gape += ((senses.Foe ? 1.0f : 0.0f) - m_Gape) * (1.0f - std::exp(-6.0f * dt)); Trail(); return; }
				const vec3 toward = senses.Player + vec3(0.0f, 0.6f, 0.0f) - m_Body.Position;
				const float distance = glm::length(toward);
				const bool prey = Hunts(senses) && distance < 14.0f;
				m_Gape += ((m_Dart > 0.0f ? 1.0f : 0.0f) - m_Gape) * (1.0f - std::exp(-10.0f * dt));
				if (m_Dart > 0.0f)
				{
					m_Dart -= dt;
					if (!Swim(senses.Where, m_Way * 7.0f, 7.0f, dt)) m_Dart = 0.0f;
					if (prey && distance < 1.2f) { senses.Prey->Blow(m_Body.Position, 10.0f); if (senses.Heard) senses.Heard(Sound::Strike, m_Body.Position); m_Dart = 0.0f; }
					if (m_Dart <= 0.0f) m_Rest = 3.5f + 2.0f * senses.Dice.Unit();
				}
				else if (prey)   // rounds it, at a distance
				{
					const vec3 flat = glm::normalize(vec3(toward.x, 0.0f, toward.z) + vec3(1e-3f, 0.0f, 0.0f));
					const vec3 round = vec3(flat.z, 0.0f, -flat.x) * m_Side + flat * glm::clamp((distance - 5.0f) * 0.5f, -1.0f, 1.0f);
					if (!Swim(senses.Where, glm::normalize(round) * 3.2f + vec3(0.0f, glm::clamp(toward.y, -1.0f, 1.0f), 0.0f), 3.0f, dt)) m_Side = -m_Side;
					if ((m_Rest -= dt) <= 0.0f && distance < 8.0f) { m_Way = glm::normalize(toward + vec3(1e-3f)); m_Dart = 1.1f; }
				}
				else
				{
					if ((m_Until -= dt) <= 0.0f) { m_Until = 4.0f + 4.0f * senses.Dice.Unit(); m_Heading += 2.0f * (senses.Dice.Unit() - 0.5f); }
					const float yaw = m_Heading + 0.5f * std::sin(m_Age * 1.6f);
					if (!Swim(senses.Where, { std::sin(yaw) * 1.6f, 0.4f * std::sin(m_Age * 0.7f), std::cos(yaw) * 1.6f }, 2.5f, dt)) m_Heading += 1.5f * dt;
				}
				Trail();
			}

		private:
			static constexpr int kRings = 9;
			static constexpr float kGap = 0.36f;

			void Trail()
			{
				if (!m_Laid) { for (int i = 0; i < kRings; ++i) m_Rings[std::size_t(i)] = m_Body.Position - vec3(std::sin(Yaw), 0.0f, std::cos(Yaw)) * (kGap * float(i + 1)); m_Laid = true; }
				vec3 before = m_Body.Position;
				for (vec3& ring : m_Rings)
				{
					const vec3 gap = ring - before;
					if (const float far = glm::length(gap); far > kGap) ring = before + gap * (kGap / far);
					before = ring;
				}
			}

			static glm::mat3 Facing(const vec3& along)
			{
				const vec3 z = glm::length(along) > 1e-3f ? glm::normalize(along) : vec3(0, 0, 1);
				const vec3 x = glm::normalize(glm::cross(std::abs(z.y) > 0.98f ? vec3(1, 0, 0) : vec3(0, 1, 0), z));
				return { x, glm::cross(z, x), z };
			}

			Tiles m_Tiles;
			std::array<vec3, kRings> m_Rings{};
			vec3 m_Way{ 0.0f };
			bool m_Laid = false;
			float m_Until = 0.0f, m_Heading = 0.0f, m_Side = 1.0f, m_Rest = 2.0f, m_Dart = 0.0f, m_Gape = 0.0f;
		};
	}

	void AddReefKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("ecaille"), set.Index("dalle"), set.Index("lueur") };
		const auto add = [&](const char* key, const char* name, int most, float width, float height, std::function<std::unique_ptr<Creature>()> make, float chance)
		{
			CreatureKind kind{ key, name, most, width, height, [](const Place&) { return true; }, std::move(make), 0, "", chance };
			kind.Swims = true;
			kinds.push_back(std::move(kind));
		};
		const auto school = std::make_shared<School>();
		add("etincelle", "Glint", 10, 0.25f, 0.25f, [tiles, school, n = 0]() mutable { return std::make_unique<Glint>(tiles, school, n++); }, 1.0f);
		add("dos_mousse", "Mossback", 2, 1.2f, 0.7f, [tiles] { return std::make_unique<Mossback>(tiles); }, 0.4f);
		add("marche_cote", "Sidler", 4, 0.7f, 0.45f, [tiles] { return std::make_unique<Sidler>(tiles); }, 0.7f);
		add("longue_anguille", "Longcoil", 1, 0.6f, 0.55f, [tiles] { return std::make_unique<Longcoil>(tiles); }, 0.3f);
		kinds.back().Hostile = true;
	}
}
