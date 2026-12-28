#include "Bestiary.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	// Those of the sea.
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Skin, Shell, Slab, Lamp; };

		// Weighs nothing in the water and never leaves it by itself. Derive from it to give one its ways.
		class Swimmer : public Creature
		{
		public:
			using Creature::Creature;

		protected:
			float Gravity() const override { return m_Body.InFluid() ? 0.0f : 24.0f; }
			static bool Wet(const World& world, const vec3& at) { return world.TraitsAt(BlockAt(at)).Fluid; }

			// Goes that way, but not out of the water nor into what stands there. False: it was turned back.
			bool Swim(const World& world, vec3 wanted, float haste, float dt)
			{
				if (!m_Body.InFluid()) { m_Body.Velocity.x *= std::exp(-3.0f * dt); m_Body.Velocity.z *= std::exp(-3.0f * dt); return false; }
				const vec3 middle = m_Body.Position + vec3(0.0f, m_Body.Height * 0.5f, 0.0f);
				bool free = true;
				if (const vec3 flat(wanted.x, 0.0f, wanted.z); glm::length(flat) > 0.05f && !Open(world, middle + glm::normalize(flat) * (m_Body.Width * 0.5f + 0.7f))) { wanted.x = wanted.z = 0.0f; wanted.y = std::max(wanted.y, 0.8f); free = false; }
				if (wanted.y > -0.4f && !Wet(world, m_Body.Position + vec3(0.0f, m_Body.Height + 0.7f, 0.0f))) wanted.y = -0.4f;
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-haste * dt));
				if (glm::length(glm::vec2(wanted.x, wanted.z)) > 0.1f) TurnTo(std::atan2(wanted.x, wanted.z), 5.0f, dt);
				return free;
			}

		private:
			static bool Open(const World& world, const vec3& at) { return Wet(world, at); }
		};

		// What a school of them does together.
		struct School { float Heading = 0.0f, Until = 0.0f, Rise = 0.0f; };

		// Thin ribbons that go together, and part before who comes near.
		class Ribbonfin final : public Swimmer
		{
		public:
			Ribbonfin(const Tiles& tiles, std::shared_ptr<School> school, int turn) : Swimmer(4.0f, 0.35f, 0.35f), m_Tiles(tiles), m_School(std::move(school)), m_Turn(float(turn)) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.5f) ? Drop{ "nageoire", 1 } : Drop{ "corallin", 1 }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 color = glm::mix(vec3(1.0f, 0.62f, 0.44f), vec3(0.98f, 0.86f, 0.52f), 0.5f + 0.5f * std::sin(m_Turn * 1.7f));
				for (int i = 0; i < 5; ++i)   // a wave goes down its length
				{
					const float back = float(i) * 0.13f, wave = std::sin(m_Age * 9.0f - float(i) * 1.1f + m_Turn) * 0.035f * float(i);
					out.push_back(Part(m_Tiles.Shell, { wave, 0.18f, 0.22f - back }, { 0.022f, 0.10f - 0.014f * float(i), 0.075f }, i % 2 ? color * 0.72f : color, { 0, wave * 3.0f, 0 }));
				}
				for (const float side : { -1.0f, 1.0f }) out.push_back(Part(m_Tiles.Lamp, { side * 0.025f, 0.21f, 0.25f }, vec3(0.014f), { 0.12f, 0.10f, 0.20f }));
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				if ((m_School->Until -= dt * 0.2f) <= 0.0f) { m_School->Until = 1.0f + senses.Dice.Unit(); m_School->Heading += 2.4f * (senses.Dice.Unit() - 0.5f); m_School->Rise = senses.Dice.Unit() - 0.5f; }
				const vec3 away = m_Body.Position - senses.Player;
				const float yaw = m_School->Heading + 0.4f * std::sin(m_Turn * 2.3f + m_Age * 0.6f);
				vec3 wanted(std::sin(yaw) * 1.7f, m_School->Rise * 0.6f + 0.2f * std::sin(m_Age + m_Turn), std::cos(yaw) * 1.7f);
				if (glm::length(away) < 3.2f) wanted = glm::normalize(away + vec3(1e-3f)) * 4.6f;
				if (!Swim(senses.Where, wanted, 4.0f, dt)) m_School->Heading += 1.8f * dt;
			}

		private:
			Tiles m_Tiles;
			std::shared_ptr<School> m_School;
			float m_Turn;
		};

		// A lit bell that opens and closes to rise. What hangs from it stings.
		class Bellmote final : public Swimmer
		{
		public:
			explicit Bellmote(const Tiles& tiles) : Swimmer(10.0f, 0.7f, 1.0f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "eclat_luminelle", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float beat = 0.5f + 0.5f * std::sin(m_Age * 2.2f), wide = 0.30f + 0.06f * beat;
				for (int ring = 0; ring < 3; ++ring)
				{
					const float at = float(ring) / 2.0f, half = wide * (1.0f - 0.32f * at);
					BodyPart part = Part(m_Tiles.Shell, { 0, 0.62f + 0.11f * float(ring), 0 }, { half, 0.06f, half }, glm::mix(vec3(0.44f, 0.72f, 0.98f), vec3(0.86f, 0.72f, 1.0f), at), { 0, 0.785f * float(ring), 0 });
					part.Glow = 0.55f;
					out.push_back(part);
				}
				for (int i = 0; i < 6; ++i)
				{
					const float around = float(i) * 1.0472f, sway = 0.22f * std::sin(m_Age * 1.6f + float(i));
					BodyPart part = Part(m_Tiles.Lamp, { std::sin(around) * wide * 0.7f, 0.28f, std::cos(around) * wide * 0.7f }, { 0.014f, 0.29f, 0.014f }, { 0.72f, 0.92f, 1.0f }, { sway, 0, sway * 0.6f });
					part.Glow = 0.8f;
					out.push_back(part);
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				if ((m_Until -= dt) <= 0.0f) { m_Until = 4.0f + 5.0f * senses.Dice.Unit(); m_Heading = senses.Dice.Unit() * 6.28f; m_Rise = senses.Dice.Unit() - 0.55f; }
				if (!Swim(senses.Where, { std::sin(m_Heading) * 0.35f, m_Rise * 0.5f + 0.45f * std::sin(m_Age * 2.2f), std::cos(m_Heading) * 0.35f }, 1.5f, dt)) m_Until = 0.0f;
				m_Sting -= dt;
				const vec3 gap = senses.Player + vec3(0.0f, 0.9f, 0.0f) - (m_Body.Position + vec3(0.0f, 0.4f, 0.0f));
				if (senses.Prey && m_Sting <= 0.0f && glm::length(glm::vec2(gap.x, gap.z)) < 0.8f && std::abs(gap.y) < 1.4f) { senses.Prey->Blow(m_Body.Position, 6.0f); m_Sting = 1.4f; }
			}

		private:
			Tiles m_Tiles;
			float m_Until = 0.0f, m_Heading = 0.0f, m_Rise = 0.0f, m_Sting = 0.0f;
		};

		// Lies on the bottom like one more stone, then springs with all its mouth.
		class Snagjaw final : public Swimmer
		{
		public:
			explicit Snagjaw(const Tiles& tiles) : Swimmer(26.0f, 0.95f, 0.7f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.75f) ? Drop{ "dent_mer", dice.Range(1, 2) } : Drop{ "perle", 1 }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 stone(0.46f, 0.42f, 0.58f), inside(0.96f, 0.44f, 0.46f);
				const float open = m_Mouth * 0.75f;
				out.push_back(Part(m_Tiles.Slab, { 0, 0.30f, -0.18f }, { 0.40f, 0.24f, 0.34f }, stone));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.38f + 0.14f * m_Mouth, 0.30f }, { 0.36f, 0.12f, 0.30f }, stone * 1.12f, { -open, 0, 0 }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.14f - 0.04f * m_Mouth, 0.30f }, { 0.38f, 0.10f, 0.32f }, stone * 0.86f, { open * 0.5f, 0, 0 }));
				if (m_Mouth > 0.1f) out.push_back(Part(m_Tiles.Skin, { 0, 0.26f, 0.12f }, { 0.30f, 0.14f, 0.08f }, inside));
				for (int i = 0; i < 4; ++i) out.push_back(Part(m_Tiles.Shell, { -0.24f + 0.16f * float(i), 0.24f, 0.56f }, { 0.035f, 0.08f, 0.035f }, { 0.98f, 0.92f, 0.84f }));
				const float tail = std::sin(m_Age * (m_Lunge > 0.0f ? 16.0f : 1.5f)) * 0.35f;
				out.push_back(Part(m_Tiles.Shell, { std::sin(tail) * -0.24f, 0.32f, -0.72f }, { 0.04f, 0.20f, 0.24f }, stone * 0.8f, { 0, tail, 0 }));
				for (const float side : { -1.0f, 1.0f })
				{
					BodyPart eye = Part(m_Tiles.Lamp, { side * 0.26f, 0.53f + 0.10f * m_Mouth, 0.22f }, vec3(0.05f), { 1.0f, 0.84f, 0.40f });
					eye.Glow = 0.8f;
					out.push_back(eye);
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player + vec3(0.0f, 0.6f, 0.0f) - m_Body.Position;
				const float distance = glm::length(toward);
				const bool prey = senses.Prey && !m_Friend && Wet(senses.Where, senses.Player + vec3(0.0f, 0.3f, 0.0f));
				m_Rest -= dt;
				m_Mouth += ((m_Lunge > 0.0f || m_Aiming > 0.0f ? 1.0f : 0.0f) - m_Mouth) * (1.0f - std::exp(-10.0f * dt));
				if (m_Lunge > 0.0f)
				{
					m_Lunge -= dt;
					if (!Swim(senses.Where, m_Way * 8.0f, 9.0f, dt)) m_Lunge = 0.0f;
					if (prey && distance < 1.35f) { senses.Prey->Blow(m_Body.Position, 13.0f); if (senses.Heard) senses.Heard(Sound::Strike, m_Body.Position); m_Lunge = 0.0f; }
					if (m_Lunge <= 0.0f) m_Rest = 2.2f + senses.Dice.Unit();
					return;
				}
				if (m_Aiming > 0.0f)   // the mouth opens: time to get out of the way
				{
					TurnTo(std::atan2(toward.x, toward.z), 8.0f, dt);
					Swim(senses.Where, vec3(0.0f, 0.3f, 0.0f), 4.0f, dt);
					if ((m_Aiming -= dt) <= 0.0f && prey) { m_Way = glm::normalize(toward + vec3(1e-3f)); m_Lunge = 1.0f; }
					return;
				}
				if (prey && distance < 7.5f && m_Rest <= 0.0f) { m_Aiming = 0.55f; return; }
				// Nearer when it lost its prey from sight, else down to the bottom.
				const vec3 slow = prey && distance < 13.0f && distance > 6.0f ? glm::normalize(toward) * 1.6f : vec3(0.0f, -1.2f, 0.0f);
				Swim(senses.Where, slow, 2.5f, dt);
			}

		private:
			Tiles m_Tiles;
			vec3 m_Way{ 0.0f };
			float m_Lunge = 0.0f, m_Aiming = 0.0f, m_Rest = 1.0f, m_Mouth = 0.0f;
		};

		// Wide as a table, and in no hurry. Its wings beat once in a while.
		class Broadsail final : public Swimmer
		{
		public:
			explicit Broadsail(const Tiles& tiles) : Swimmer(30.0f, 1.7f, 0.6f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "nageoire", dice.Range(3, 5) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 back(0.28f, 0.40f, 0.62f), rim(0.62f, 0.84f, 0.94f);
				out.push_back(Part(m_Tiles.Skin, { 0, 0.30f, 0 }, { 0.36f, 0.12f, 0.72f }, back));
				for (const float side : { -1.0f, 1.0f })
				{
					float x = 0.34f, y = 0.30f;
					for (int i = 0; i < 3; ++i)   // each part of the wing follows the one before
					{
						const float lift = 0.42f * std::sin(m_Age * 1.8f - 0.7f * float(i)), half = 0.24f - 0.03f * float(i);
						x += std::cos(lift) * half;
						y += std::sin(lift) * half;
						out.push_back(Part(m_Tiles.Skin, { side * x, y, 0.06f - 0.10f * float(i) }, { half + 0.02f, 0.05f, 0.58f - 0.15f * float(i) }, glm::mix(back, rim, float(i) * 0.35f), { 0, 0, side * lift }));
						x += std::cos(lift) * half;
						y += std::sin(lift) * half;
					}
					BodyPart eye = Part(m_Tiles.Lamp, { side * 0.30f, 0.40f, 0.62f }, vec3(0.045f), { 0.96f, 0.96f, 0.84f });
					eye.Glow = 0.5f;
					out.push_back(eye);
				}
				for (int i = 0; i < 4; ++i) out.push_back(Part(m_Tiles.Shell, { 0.05f * std::sin(m_Age * 1.8f - float(i)), 0.30f, -0.90f - 0.28f * float(i) }, { 0.035f, 0.03f, 0.15f }, rim * (0.9f - 0.12f * float(i))));
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				if ((m_Until -= dt) <= 0.0f) { m_Until = 5.0f + 5.0f * senses.Dice.Unit(); m_Heading += 1.6f * (senses.Dice.Unit() - 0.5f); m_Rise = 0.7f * (senses.Dice.Unit() - 0.5f); }
				if (!Swim(senses.Where, { std::sin(m_Heading) * 1.5f, m_Rise, std::cos(m_Heading) * 1.5f }, 1.5f, dt)) m_Heading += 1.2f * dt;
			}

		private:
			Tiles m_Tiles;
			float m_Until = 0.0f, m_Heading = 0.0f, m_Rise = 0.0f;
		};
	}

	void AddSeaKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("ecaille"), set.Index("dalle"), set.Index("lueur") };
		const auto add = [&](const char* key, const char* name, int most, float width, float height, std::function<std::unique_ptr<Creature>()> make, float chance)
		{
			CreatureKind kind{ key, name, most, width, height, [](const Place&) { return true; }, std::move(make), 0, "", chance };
			kind.Swims = true;
			kinds.push_back(std::move(kind));
		};
		const auto school = std::make_shared<School>();
		add("rubanelle", "Ribbonfin", 8, 0.35f, 0.35f, [tiles, school, n = 0]() mutable { return std::make_unique<Ribbonfin>(tiles, school, n++); }, 1.0f);
		add("cloche_mer", "Bellmote", 4, 0.7f, 1.0f, [tiles] { return std::make_unique<Bellmote>(tiles); }, 0.7f);
		add("machoire", "Snagjaw", 2, 0.95f, 0.7f, [tiles] { return std::make_unique<Snagjaw>(tiles); }, 0.4f);
		add("grande_voile", "Broadsail", 1, 1.7f, 0.6f, [tiles] { return std::make_unique<Broadsail>(tiles); }, 0.25f);
	}
}
