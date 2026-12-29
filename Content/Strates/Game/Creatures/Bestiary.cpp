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

		struct Tiles { std::uint16_t Shell, Skin, Slab, Lamp; };

		// Grazes under a shell of thin beds of slate, one more for each year.
		class Feuilletin final : public Walker
		{
		public:
			Feuilletin(const Tiles& tiles, int beds) : Walker(10.0f, 0.9f, 0.85f), m_Tiles(tiles), m_Beds(beds) { m_Pace = 0.9f; m_Flight = 3.0f; }
			Drop Leaves(Random& dice) const override { return { "feuillet", dice.Range(1, 2) }; }
			const char* Craves() const override { return "clochelume"; }
			const char* Sheds() const override { return "feuillet"; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 skin(0.50f, 0.66f, 0.58f);
				const float breath = std::sin(m_Age * 2.0f) * 0.012f;
				out.push_back(Part(m_Tiles.Skin, { 0, 0.34f, 0 }, { 0.30f, 0.12f, 0.44f }, skin));
				for (int i = 0; i < m_Beds; ++i)
				{
					const float up = float(i) / float(m_Beds), lean = (i % 2 ? 1.0f : -1.0f) * 0.05f;
					out.push_back(Part(m_Tiles.Shell, { lean, 0.50f + float(i) * 0.085f + breath * float(i), -0.05f }, { 0.44f * (1.0f - up * 0.55f), 0.034f, 0.50f * (1.0f - up * 0.5f) },
						glm::mix(vec3(0.62f, 0.50f, 0.74f), vec3(1.0f, 0.74f, 0.58f), up), { 0, lean * 2.0f, 0 }));
				}
				const float nod = std::sin(m_Age * 0.7f) * 0.08f;
				// A wedge of a head, and two long feelers rather than ears.
				out.push_back(Part(m_Tiles.Skin, { 0, 0.32f + nod, 0.54f }, { 0.15f, 0.09f, 0.14f }, skin * 1.1f, { nod * 2.0f, 0.785f, 0 }));
				for (int side = -1; side <= 1; side += 2)
				{
					out.push_back(Part(m_Tiles.Skin, { 0.12f * float(side), 0.52f + nod, 0.70f }, { 0.012f, 0.012f, 0.17f }, vec3(0.95f, 0.80f, 0.55f), { -0.7f + nod, 0.35f * float(side), 0 }));
					out.push_back(Part(m_Tiles.Lamp, { 0.10f * float(side), 0.44f + nod, 0.64f }, vec3(0.028f), { 0.10f, 0.06f, 0.14f }));
					for (int leg = 0; leg < 3; ++leg)
					{
						const float swing = std::sin(Stride() * 5.0f + float(leg) * 2.1f + (side > 0 ? 3.14f : 0.0f));
						out.push_back(Part(m_Tiles.Skin, { 0.27f * float(side), 0.13f + std::max(0.0f, swing) * 0.05f, 0.28f - 0.28f * float(leg) + swing * 0.06f }, { 0.06f, 0.13f, 0.06f }, skin * 0.8f));
					}
				}
			}

		private:
			Tiles m_Tiles;
			int m_Beds;
		};

		// Measures the marshes and the dunes on three very long legs, a dish of nectar at the top.
		class Arpenteur final : public Walker
		{
		public:
			explicit Arpenteur(const Tiles& tiles) : Walker(16.0f, 0.9f, 2.7f), m_Tiles(tiles) { m_Pace = 1.7f; m_Flight = 5.0f; }
			Drop Leaves(Random& dice) const override { return { "nectar", dice.Range(1, 3) }; }
			const char* Craves() const override { return "epi_thermelle"; }
			const char* Sheds() const override { return "nectar"; }
			float Saddle() const override { return 1.55f; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 bark(0.40f, 0.66f, 0.66f);
				const float sway = std::sin(m_Age * 1.1f) * 0.05f;
				for (int leg = 0; leg < 3; ++leg)
				{
					const float around = float(leg) * 2.0944f + 0.5f, swing = std::sin(Stride() * 1.9f + float(leg) * 2.0944f) * 0.22f;
					const vec3 out_(std::sin(around), 0.0f, std::cos(around));
					out.push_back(Part(m_Tiles.Skin, vec3(0, 1.62f, 0) + out_ * 0.20f, { 0.05f, 0.62f, 0.05f }, bark, { 0.22f * out_.z - swing * 0.5f, 0, -0.22f * out_.x }));
					out.push_back(Part(m_Tiles.Skin, vec3(0, 0.54f, swing * 0.7f) + out_ * 0.36f, { 0.04f, 0.56f, 0.04f }, bark * 0.8f, { swing * 0.6f, 0, 0 }));
				}
				out.push_back(Part(m_Tiles.Shell, { sway, 2.26f, 0 }, { 0.34f, 0.07f, 0.34f }, { 0.74f, 0.68f, 0.92f }, { sway, 0.785f, sway }));
				out.push_back(Part(m_Tiles.Shell, { sway, 2.38f, 0 }, { 0.44f, 0.05f, 0.44f }, { 0.86f, 0.80f, 1.0f }, { sway, 0.0f, sway }));
				BodyPart nectar = Part(m_Tiles.Lamp, { sway, 2.45f, 0 }, { 0.26f, 0.04f, 0.26f }, { 1.0f, 0.72f, 0.34f }, { sway, 0.4f, sway });
				nectar.Glow = 0.7f;
				out.push_back(nectar);
				out.push_back(Part(m_Tiles.Skin, { sway, 2.12f, 0.36f }, { 0.05f, 0.05f, 0.24f }, bark * 1.2f, { 0.5f, 0, 0 }));   // the feeler it finds its way with
			}

		private:
			Tiles m_Tiles;
		};

		// A light adrift in the night, that comes to see who passes.
		class Lucine final : public Creature
		{
		public:
			explicit Lucine(const Tiles& tiles) : Creature(4.0f, 0.4f, 0.4f), m_Tiles(tiles) {}
			Drop Leaves(Random&) const override { return { "eclat_luminelle", 1 }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				// A wick, a small flame, and a turning ring of thin petals like a seed on the wind.
				out.push_back(Part(m_Tiles.Skin, { 0, 0.05f, 0 }, { 0.012f, 0.13f, 0.012f }, { 0.55f, 0.45f, 0.60f }));
				BodyPart core = Part(m_Tiles.Lamp, { 0, 0.22f, 0 }, vec3(0.055f), { 1.0f, 0.93f, 0.70f }, { m_Age, m_Age * 1.3f, 0 });
				core.Glow = 1.0f;
				out.push_back(core);
				for (int i = 0; i < 6; ++i)
				{
					const float around = float(i) * 1.0472f + m_Age * 0.9f, open = 0.15f + 0.03f * std::sin(m_Age * 3.0f);
					BodyPart petal = Part(m_Tiles.Lamp, { std::sin(around) * open, 0.25f, std::cos(around) * open }, { 0.030f, 0.008f, 0.085f }, i % 2 ? vec3(0.62f, 0.92f, 0.86f) : vec3(0.96f, 0.72f, 0.86f), { -0.55f, around, 0 });
					petal.Glow = 0.75f;
					out.push_back(petal);
				}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			void Think(Senses& senses, float dt) override
			{
				if (const vec3 gap = senses.Player - m_Body.Position; (m_Until -= dt) <= 0.0f || (glm::dot(gap, gap) < 9.0f && m_Until < 1.5f))
				{
					m_Until = 2.0f + senses.Dice.Unit() * 3.0f;
					const vec3 toward = senses.Player - m_Body.Position;
					const bool curious = glm::dot(toward, toward) < 256.0f && senses.Dice.Chance(0.5f);
					m_Heading = glm::dot(toward, toward) < 12.0f ? std::atan2(-toward.x, -toward.z)   // not in one's face
						: curious ? std::atan2(toward.x, toward.z) + (senses.Dice.Unit() - 0.5f) : senses.Dice.Unit() * 6.28f;
				}
				int ground = 0;   // keeps two or three blocks above whatever is below
				const glm::ivec3 at = BlockAt(m_Body.Position);
				while (ground < 6 && !senses.Where.TraitsAt(at - glm::ivec3(0, ground, 0)).Solid && !senses.Where.TraitsAt(at - glm::ivec3(0, ground, 0)).Fluid) ++ground;
				const vec3 wanted(std::sin(m_Heading) * 0.9f, (2.6f - float(ground)) * 0.5f + std::sin(m_Age * 1.7f) * 0.4f, std::cos(m_Heading) * 0.9f);
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-2.0f * dt));
			}

		private:
			Tiles m_Tiles;
			float m_Until = 0.0f, m_Heading = 0.0f;
		};

		// Slabs of cold rock that stir in the dark and gather around what is warm. Does not bite: takes
		// warmth. Keeps away from lamps, and settles back into the ground by day.
		class Grisou final : public Walker
		{
		public:
			explicit Grisou(const Tiles& tiles) : Walker(14.0f, 0.8f, 1.3f), m_Tiles(tiles) { m_Pace = 0.8f; }
			Drop Leaves(Random& dice) const override { return { "eclat_braisite", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float pull = m_Hunting ? 1.0f : 0.3f;
				for (int i = 0; i < 4; ++i)
				{
					const float turn = m_Age * (i % 2 ? 0.9f : -0.7f) * (0.4f + pull) + float(i);
					const float up = 0.16f + float(i) * 0.31f + std::sin(m_Age * 2.4f + float(i) * 1.3f) * 0.035f * (1.0f + pull);
					out.push_back(Part(m_Tiles.Slab, { 0, up, 0 }, { 0.40f - 0.06f * float(i), 0.09f, 0.34f - 0.045f * float(i) }, { 0.62f, 0.60f, 0.78f }, { 0, turn, 0.05f * std::sin(turn) }));
				}
				for (int i = 0; i < 3; ++i)   // the stolen warmth, between the slabs
				{
					BodyPart ember = Part(m_Tiles.Lamp, { 0, 0.315f + float(i) * 0.31f, 0 }, vec3(0.07f + 0.03f * pull), glm::mix(vec3(0.45f, 0.30f, 0.75f), vec3(1.0f, 0.42f, 0.20f), pull), { m_Age, m_Age, 0 });
					ember.Glow = 0.5f + 0.5f * pull;
					out.push_back(ember);
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const std::uint8_t light = senses.Where.GetLight(BlockAt(m_Body.Position + vec3(0.0f, 0.6f, 0.0f)));
				if (senses.Night < 0.25f && (light >> 4) > 8) m_Vigour -= dt * 2.0f;   // the morning
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(toward), yaw = std::atan2(toward.x, toward.z);
				m_Hunting = senses.Prey && distance < (senses.Night > 0.8f && (light >> 4) > 8 ? 26.0f : 18.0f);   // under the sky it feels one from further
				if ((light & 15) > 8) { Go(senses.Where, yaw + 3.14159f, 2.6f, dt); m_Hunting = false; return; }   // too bright
				if (!m_Hunting) { Walker::Think(senses, dt); return; }
				Go(senses.Where, yaw, distance > 1.3f ? 2.9f : 0.0f, dt);
				if (distance < 1.9f)
				{
					senses.Prey->Chill(9.0f * dt);
					if (senses.Prey->Warmth() <= 0.0f && (m_Grip -= dt) <= 0.0f) { senses.Prey->Blow(m_Body.Position, 9.0f); m_Grip = 1.2f; }
				}
			}

		private:
			Tiles m_Tiles;
			bool m_Hunting = false;
			float m_Grip = 0.0f;
		};

		// The Overburden: all the weight of the ground above, woken by a bell. Plates turn around a
		// molten heart. Closed, they turn blows aside; each time it lets itself fall the ground shakes
		// and they stay open a moment: that is when to strike.
		class Overburden final : public Creature
		{
		public:
			explicit Overburden(const Tiles& tiles) : Creature(kWhole, 2.6f, 3.4f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "coeur_strate", dice.Range(5, 7) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }

			void Strike(float strength, const vec3&) override
			{
				m_Vigour -= strength * (m_Open > 0.0f ? 1.0f : 0.2f);
				m_Flash = m_Open > 0.0f ? 1.0f : 0.25f;
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const float open = glm::clamp(m_Open * 2.0f, 0.0f, 1.0f), beat = 0.5f + 0.5f * std::sin(m_Age * (3.0f + 5.0f * (1.0f - Greatness())));
				BodyPart heart = Part(m_Tiles.Lamp, { 0, 1.7f, 0 }, vec3(0.55f + 0.06f * beat), glm::mix(vec3(0.95f, 0.30f, 0.16f), vec3(1.0f, 0.78f, 0.35f), beat * (0.4f + 0.6f * open)), { m_Age * 0.6f, m_Age * 0.4f, 0 });
				heart.Glow = 1.0f;
				out.push_back(heart);
				const vec3 beds[4] = { { 0.50f, 0.46f, 0.64f }, { 0.92f, 0.70f, 0.42f }, { 0.90f, 0.58f, 0.56f }, { 0.52f, 0.68f, 0.78f } };
				for (int ring = 0; ring < 3; ++ring)
					for (int i = 0; i < 6; ++i)
					{
						const float around = float(i) * 1.0472f + m_Age * (ring % 2 ? -0.5f : 0.7f) + float(ring) * 0.5f;
						const float far = (ring == 1 ? 1.05f : 0.80f) + 0.75f * open;
						out.push_back(Part(m_Tiles.Slab, { std::sin(around) * far, 0.75f + 0.95f * float(ring), std::cos(around) * far }, { 0.50f, 0.42f, 0.13f }, beds[(ring + i) % 4], { (float(ring) - 1.0f) * -0.35f + 0.5f * open, around, 0 }));
					}
				out.push_back(Part(m_Tiles.Slab, { 0, 3.15f + 0.4f * open, 0 }, { 0.85f, 0.14f, 0.85f }, beds[0], { 0, m_Age * 0.3f, 0 }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.16f, 0 }, { 1.0f, 0.16f, 1.0f }, beds[0] * 0.8f, { 0, -m_Age * 0.3f, 0 }));
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(glm::vec2(toward.x, toward.z));
				vec3& velocity = m_Body.Velocity;
				m_Open = std::max(0.0f, m_Open - dt);
				if (m_Rising && m_Body.OnGround() && m_Air > 0.15f)   // it falls back
				{
					m_Rising = false;
					m_Open = 3.0f;
					if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position);
					if (senses.Prey && distance < 6.0f && std::abs(toward.y) < 1.2f) senses.Prey->Blow(m_Body.Position, 30.0f * (1.0f - distance / 9.0f));   // a jump avoids it
					velocity = vec3(0.0f);
				}
				m_Air = m_Rising ? m_Air + dt : 0.0f;
				// At two thirds and at one third, chillcairns come to its warmth.
				if (const int third = int(Greatness() * 3.0f); third < m_Third)
				{
					m_Third = third;
					if (senses.Calls) for (int side = -1; side <= 1; side += 2) senses.Calls->push_back({ "grisou", m_Body.Position + vec3(3.0f * float(side), 1.0f, 0.0f) });
				}
				if (m_Rising || m_Open > 0.0f) return;
				TurnTo(std::atan2(toward.x, toward.z), 1.5f, dt);
				const float speed = distance > 2.2f ? 2.3f + 1.2f * (1.0f - Greatness()) : 0.0f;
				const vec3 way = distance > 0.01f ? vec3(toward.x, 0.0f, toward.z) / distance : vec3(0.0f);
				velocity.x += (way.x * speed - velocity.x) * std::min(1.0f, 5.0f * dt);
				velocity.z += (way.z * speed - velocity.z) * std::min(1.0f, 5.0f * dt);
				if (m_Body.OnGround() && senses.Where.TraitsAt(BlockAt(m_Body.Position + way * 1.8f + vec3(0.0f, 0.3f, 0.0f))).Solid) velocity.y = 9.0f;
				if (senses.Prey && distance < 2.4f && std::abs(toward.y) < 3.0f && (m_Grip -= dt) <= 0.0f) { senses.Prey->Blow(m_Body.Position, 10.0f); m_Grip = 1.0f; }
				if ((m_Until -= dt) <= 0.0f && m_Body.OnGround() && distance < 14.0f)
				{
					m_Until = 3.0f + 2.5f * Greatness();
					m_Rising = true;
					velocity = vec3(way.x * std::min(distance, 7.0f) * 0.9f, 13.0f, way.z * std::min(distance, 7.0f) * 0.9f);
				}
			}

		private:
			static constexpr float kWhole = 170.0f;
			Tiles m_Tiles;
			float m_Until = 3.0f, m_Open = 0.0f, m_Air = 0.0f, m_Grip = 0.0f;
			int m_Third = 2;
			bool m_Rising = false;
		};

		// The Skimmer of the Upper Fold: a kite of thin plates. It wheels above, folds itself and dives.
		class Skimmer final : public Creature
		{
		public:
			explicit Skimmer(const Tiles& tiles) : Creature(24.0f, 0.9f, 0.6f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "plume", dice.Range(1, 3) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float beat = m_Diving ? -0.9f : 0.35f * std::sin(m_Age * 4.0f);
				out.push_back(Part(m_Tiles.Slab, { 0, 0.3f, 0 }, { 0.12f, 0.08f, 0.48f }, { 0.62f, 0.52f, 0.82f }, { m_Diving ? 0.7f : 0.0f, 0, 0 }));
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 0.36f, 0.46f }, vec3(0.06f), { 1.0f, 0.86f, 0.45f });
				eye.Glow = 1.0f;
				out.push_back(eye);
				for (int side = -1; side <= 1; side += 2)
					for (int vane = 0; vane < 4; ++vane)   // overlapping, shorter and shorter towards the back
					{
						const float s = float(side), length = 0.62f - 0.10f * float(vane), lift = beat * (1.0f + 0.15f * float(vane));
						out.push_back(Part(m_Tiles.Shell, { s * (0.10f + length * std::cos(lift)), 0.32f + length * std::sin(lift), 0.30f - 0.24f * float(vane) }, { length, 0.018f, 0.15f },
							glm::mix(vec3(0.92f, 0.86f, 1.0f), vec3(1.0f, 0.80f, 0.62f), float(vane) / 3.0f), { 0, 0, s * lift }));
					}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player + vec3(0.0f, 0.9f, 0.0f) - m_Body.Position;
				const float distance = glm::length(toward);
				vec3 wanted;
				m_Until -= dt;
				if (m_Diving)
				{
					wanted = distance > 0.01f ? toward / distance * 9.5f : vec3(0.0f);
					if (senses.Prey && distance < 1.3f) { senses.Prey->Blow(m_Body.Position, 9.0f); m_Diving = false; m_Until = 4.0f + 3.0f * senses.Dice.Unit(); }
					else if (m_Until <= 0.0f || !senses.Prey) { m_Diving = false; m_Until = 3.0f; }
				}
				else
				{
					// Around whoever is there, or around itself.
					const bool near = distance < 26.0f;
					const float around = m_Age * 0.7f;
					const vec3 post = near ? senses.Player + vec3(std::sin(around) * 8.0f, 6.0f, std::cos(around) * 8.0f) : m_Body.Position + vec3(std::sin(around), 0.0f, std::cos(around)) * 4.0f;
					const vec3 gap = post - m_Body.Position;
					wanted = gap * std::min(1.2f, 5.0f / std::max(glm::length(gap), 0.01f));
					if (m_Until <= 0.0f && near && senses.Prey) { m_Diving = true; m_Until = 2.2f; if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position); }
				}
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-(m_Diving ? 5.0f : 2.5f) * dt));
				if (glm::length(glm::vec2(m_Body.Velocity.x, m_Body.Velocity.z)) > 0.3f) TurnTo(std::atan2(m_Body.Velocity.x, m_Body.Velocity.z), 5.0f, dt);
			}

		private:
			Tiles m_Tiles;
			float m_Until = 4.0f;
			bool m_Diving = false;
		};

		// The Long Fold: a ribbon of plates that swims through the air, and through stone as a needle goes
		// through cloth. It wheels, sweeps down, and after a few sweeps folds itself up to rest: only then
		// do blows reach what is between its plates.
		class LongFold final : public Creature
		{
		public:
			explicit LongFold(const Tiles& tiles) : Creature(kWhole, 2.0f, 2.0f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "soie_pli", dice.Range(6, 8) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }

			void Strike(float strength, const vec3&) override
			{
				m_Vigour -= strength * (m_State == State::Folded ? 1.0f : 0.25f);
				m_Flash = m_State == State::Folded ? 1.0f : 0.25f;
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 pale(0.90f, 0.84f, 1.0f), warm(1.0f, 0.62f, 0.70f);
				const float open = m_Folding, beat = 0.5f + 0.5f * std::sin(m_Age * 4.0f);
				// The head: two long jaws of plates, a light between them.
				BodyPart light = Part(m_Tiles.Lamp, { 0, 1.0f, 0.2f }, vec3(0.34f + 0.10f * open * beat), glm::mix(vec3(0.62f, 0.95f, 0.90f), vec3(1.0f, 0.70f, 0.36f), open), { m_Age, m_Age * 0.7f, 0 });
				light.Glow = 1.0f;
				out.push_back(light);
				for (int side = -1; side <= 1; side += 2)
				{
					const float gape = 0.18f + 0.55f * open;
					out.push_back(Part(m_Tiles.Shell, { 0, 1.0f + float(side) * (0.30f + gape * 0.5f), 0.45f }, { 0.62f, 0.10f, 1.05f }, pale, { -float(side) * gape, 0, 0 }));
					out.push_back(Part(m_Tiles.Slab, { float(side) * 0.70f, 1.0f, -0.10f }, { 0.08f, 0.44f, 0.70f }, warm, { 0, float(side) * (0.25f + 0.5f * open), 0 }));
				}
				for (std::size_t i = 0; i < m_Ribbon.size(); ++i)
				{
					const vec3 ahead = (i ? m_Ribbon[i - 1] : m_Body.Position + vec3(0.0f, 1.0f, 0.0f)) - m_Ribbon[i];
					const float yaw = std::atan2(ahead.x, ahead.z), pitch = -std::atan2(ahead.y, glm::length(glm::vec2(ahead.x, ahead.z)));
					const float share = float(i) / float(m_Ribbon.size()), wide = 0.95f - 0.60f * share;
					glm::mat4 turn = glm::rotate(glm::mat4(1.0f), yaw, vec3(0, 1, 0));
					turn = glm::rotate(turn, pitch, vec3(1, 0, 0));
					turn = glm::rotate(turn, 0.45f * std::sin(m_Age * 2.0f - float(i) * 0.6f), vec3(0, 0, 1));
					BodyPart plate = Part(i % 2 ? m_Tiles.Shell : m_Tiles.Slab, vec3(0.0f), { wide, 0.09f, 0.52f }, glm::mix(i % 2 ? pale : warm, vec3(0.50f, 0.42f, 0.78f), share));
					plate.Center = m_Ribbon[i];
					plate.Turn = glm::mat3(turn);
					out.push_back(plate);
				}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			bool Ghostly() const override { return true; }

			void Think(Senses& senses, float dt) override
			{
				const vec3 head = m_Body.Position + vec3(0.0f, 1.0f, 0.0f), chest = senses.Player + vec3(0.0f, 0.9f, 0.0f);
				const float hurry = 1.0f + 0.5f * (1.0f - Greatness());
				if (m_Ribbon.empty()) m_Ribbon.assign(kPlates, head);
				m_Until -= dt;
				m_Grip = std::max(0.0f, m_Grip - dt);

				vec3 goal = m_Goal;
				float speed = 9.0f;
				switch (m_State)
				{
				case State::Wheeling:
				{
					const float around = m_Age * 0.8f * hurry;
					goal = senses.Player + vec3(std::sin(around) * 12.0f, 7.0f + 2.0f * std::sin(m_Age * 1.3f), std::cos(around) * 12.0f);
					if (m_Until > 0.0f || !senses.Prey) break;
					m_State = State::Sweeping;   // straight at where the player is now, and beyond
					m_Goal = chest + glm::normalize(chest - head + vec3(0.0f, 0.001f, 0.0f)) * 9.0f;
					m_Goal.y = std::max(m_Goal.y, senses.Player.y + 1.0f);
					m_Until = 2.4f;
					if (senses.Heard) senses.Heard(Sound::Rise, head);
					break;
				}
				case State::Sweeping:
					speed = 14.0f * hurry;
					if (m_Until > 0.0f && glm::length(m_Goal - head) > 2.0f) break;
					if (++m_Sweeps < 3) { m_State = State::Wheeling; m_Until = 2.4f / hurry; break; }
					m_Sweeps = 0;
					m_State = State::Folded;
					m_Until = 5.5f;
					break;
				case State::Folded:
				{
					vec3 away = m_Body.Position - senses.Player;
					away.y = 0.0f;
					away = glm::length(away) > 0.1f ? glm::normalize(away) : vec3(0.0f, 0.0f, 1.0f);
					goal = senses.Player + away * 3.4f + vec3(0.0f, 1.4f, 0.0f);
					if (m_Until > 0.0f) break;
					m_State = State::Wheeling;
					m_Until = 4.0f / hurry;
					break;
				}
				}
				const vec3 gap = goal - head;
				const vec3 wanted = gap * std::min(3.0f, speed / std::max(glm::length(gap), 0.01f));
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-(m_State == State::Sweeping ? 4.0f : 2.2f) * dt));
				const vec3 look = m_State == State::Folded ? chest - head : m_Body.Velocity;
				if (glm::length(glm::vec2(look.x, look.z)) > 0.3f) TurnTo(std::atan2(look.x, look.z), 5.0f, dt);

				// The ribbon follows, each plate behind the one before; folded, they pile up in a zigzag.
				m_Folding += ((m_State == State::Folded ? 1.0f : 0.0f) - m_Folding) * (1.0f - std::exp(-3.0f * dt));
				const vec3 back(-std::sin(Yaw), 0.0f, -std::cos(Yaw)), aside(back.z, 0.0f, -back.x);
				vec3 before = head + back * 0.6f;
				for (std::size_t i = 0; i < m_Ribbon.size(); ++i)
				{
					vec3& plate = m_Ribbon[i];
					const vec3 trail = plate - before;
					const float length = glm::length(trail);
					if (length > kGap) plate = before + trail / length * kGap;
					const vec3 piled = head + back * (1.2f + 0.10f * float(i)) + aside * (i % 2 ? 0.55f : -0.55f) + vec3(0.0f, -0.8f + 0.17f * float(i), 0.0f);
					plate += (piled - plate) * m_Folding * (1.0f - std::exp(-6.0f * dt));
					before = plate;
				}

				if (senses.Prey && m_State != State::Folded && m_Grip <= 0.0f)
				{
					float harm = glm::length(chest - head) < 1.9f ? (m_State == State::Sweeping ? 22.0f : 12.0f) : 0.0f;
					for (const vec3& plate : m_Ribbon) if (harm == 0.0f && glm::length(chest - plate) < 1.1f) harm = 9.0f;
					if (harm > 0.0f) { senses.Prey->Blow(m_Body.Position, harm); m_Grip = 1.3f; }
				}
				// Halfway, others come to its call.
				if (!m_Called && Greatness() < 0.5f && senses.Calls)
				{
					m_Called = true;
					for (int side = -1; side <= 1; side += 2) senses.Calls->push_back({ "voilier", senses.Player + vec3(6.0f * float(side), 7.0f, 0.0f) });
				}
			}

		private:
			enum class State { Wheeling, Sweeping, Folded };
			static constexpr float kWhole = 230.0f, kGap = 0.95f;
			static constexpr std::size_t kPlates = 16;
			Tiles m_Tiles;
			State m_State = State::Wheeling;
			std::vector<vec3> m_Ribbon;
			vec3 m_Goal{ 0.0f };
			float m_Until = 4.0f, m_Grip = 0.0f, m_Folding = 0.0f;
			int m_Sweeps = 0;
			bool m_Called = false;
		};

		// Keeps what the ones before sealed: rings of coursed stone around a light. Its front is a wall;
		// it winds up for a while before it slams.
		class Coursewarden final : public Walker
		{
		public:
			explicit Coursewarden(const Tiles& tiles) : Walker(24.0f, 0.95f, 1.9f), m_Tiles(tiles) { m_Pace = 0.8f; }
			Drop Leaves(Random& dice) const override { return { "eclat_ferrane", dice.Range(2, 4) }; }

			void Strike(float strength, const vec3& from) override
			{
				vec3 toward = from - m_Body.Position;
				toward.y = 0.0f;
				const bool front = glm::dot(toward, vec3(std::sin(Yaw), 0.0f, std::cos(Yaw))) > 0.35f * glm::length(toward);
				const vec3 before = m_Body.Velocity;
				Creature::Strike(strength * (front && m_Winding <= 0.0f ? 0.35f : 1.4f), from);
				if (front) { m_Shoved = 0.0f; m_Flash = 0.35f; }
				m_Body.Velocity = front ? before : m_Body.Velocity * 0.5f;   // heavy
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 stone(0.60f, 0.56f, 0.72f);
				const float step = std::sin(Stride() * 4.0f), raised = m_Winding > 0.0f ? 1.0f - m_Winding / kWind : 0.0f;
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					out.push_back(Part(m_Tiles.Slab, { 0.22f * s, 0.16f + std::max(0.0f, step * s) * 0.08f, step * 0.16f * s }, { 0.15f, 0.16f, 0.18f }, stone * 0.8f));
					// Two slabs for hands, joined into a wall unless it is about to strike.
					out.push_back(Part(m_Tiles.Slab, { (0.25f + 0.30f * raised) * s, 0.95f + 1.05f * raised, 0.52f - 0.30f * raised }, { 0.23f, 0.40f, 0.08f }, stone * 1.15f, { -1.2f * raised, 0, 0.3f * raised * s }));
				}
				for (int ring = 0; ring < 4; ++ring)
				{
					const float turn = 0.785f * float(ring) + std::sin(m_Age * 0.8f + float(ring)) * 0.12f;
					out.push_back(Part(m_Tiles.Shell, { 0, 0.52f + 0.29f * float(ring), 0 }, { 0.38f - 0.04f * float(ring), 0.12f, 0.30f - 0.03f * float(ring) }, glm::mix(stone, vec3(0.90f, 0.62f, 0.50f), float(ring) * 0.2f), { 0, ring % 2 ? turn - 0.785f : 0.0f, 0 }));
				}
				BodyPart heart = Part(m_Tiles.Lamp, { 0, 1.10f, -0.26f }, { 0.12f, 0.16f, 0.08f }, { 0.96f, 0.50f, 0.60f });   // on its back
				heart.Glow = 1.0f;
				out.push_back(heart);
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 1.62f, 0.0f }, vec3(0.13f), { 1.0f, 0.80f - 0.4f * raised, 0.50f - 0.3f * raised }, { m_Age, m_Age, 0 });
				eye.Glow = 1.0f;
				out.push_back(eye);
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(toward), yaw = std::atan2(toward.x, toward.z);
				m_Rest -= dt;
				if (m_Winding > 0.0f)
				{
					Go(senses.Where, Yaw, 0.0f, dt);
					if ((m_Winding -= dt) > 0.0f) return;
					m_Rest = 1.3f;
					if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position);
					// Only what is before it: one can step aside.
					if (senses.Prey && distance < 2.9f && glm::dot(glm::normalize(toward + vec3(0.0f, 1e-3f, 0.0f)), vec3(std::sin(Yaw), 0.0f, std::cos(Yaw))) > 0.5f) senses.Prey->Blow(m_Body.Position, 19.0f);
					return;
				}
				if (!senses.Prey || distance > 20.0f) { Walker::Think(senses, dt); return; }
				Go(senses.Where, yaw, distance > 1.8f && m_Rest < 0.7f ? 2.5f : 0.0f, dt);
				if (distance < 2.3f && m_Rest <= 0.0f) m_Winding = kWind;
			}

		private:
			static constexpr float kWind = 0.75f;   // seconds, hands up
			Tiles m_Tiles;
			float m_Winding = 0.0f, m_Rest = 1.0f;
		};

		// Splinters of luminel that fly as one, in short straight darts, and scatter when struck.
		class Splinterling final : public Creature
		{
		public:
			explicit Splinterling(const Tiles& tiles) : Creature(11.0f, 0.5f, 0.5f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "eclat_luminelle", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float wide = 0.18f + 0.35f * m_Flash + (m_Darting ? -0.08f : 0.03f * std::sin(m_Age * 3.0f));
				for (int i = 0; i < 6; ++i)
				{
					const float turn = m_Age * (m_Darting ? 9.0f : 2.2f) + float(i) * 1.047f;
					BodyPart part = Part(m_Tiles.Lamp, { std::sin(turn) * wide, 0.25f + std::cos(turn) * wide, 0.06f * float(i % 3) }, { 0.035f, 0.035f, 0.15f }, glm::mix(vec3(0.50f, 0.80f, 1.0f), vec3(0.86f, 0.62f, 1.0f), float(i % 3) * 0.5f), { 0.3f * std::sin(turn), 0.3f * std::cos(turn), turn });
					part.Glow = 0.8f;
					out.push_back(part);
				}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player + vec3(0.0f, 1.0f, 0.0f) - m_Body.Position;
				const float distance = glm::length(toward);
				vec3 wanted(0.0f);
				if ((m_Until -= dt) <= 0.0f)
				{
					const bool hunts = senses.Prey && distance < 13.0f;
					m_Darting = !m_Darting && hunts;
					m_Until = m_Darting ? 0.55f : 0.8f + 0.9f * senses.Dice.Unit();
					m_Way = m_Darting ? toward / std::max(distance, 0.01f) : glm::normalize(vec3(senses.Dice.Unit() - 0.5f, (senses.Dice.Unit() - 0.5f) * 0.6f + (hunts ? 0.15f : 0.0f), senses.Dice.Unit() - 0.5f) + vec3(1e-4f));
				}
				wanted = m_Way * (m_Darting ? 9.0f : 1.5f);
				if (m_Darting && senses.Prey && distance < 0.95f) { senses.Prey->Blow(m_Body.Position, 4.0f); m_Darting = false; m_Way = -m_Way; m_Until = 1.0f; }
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-(m_Darting ? 12.0f : 3.0f) * dt));
				if (distance < 13.0f) TurnTo(std::atan2(toward.x, toward.z), 6.0f, dt);
			}

		private:
			Tiles m_Tiles;
			vec3 m_Way{ 0.0f };
			float m_Until = 1.0f;
			bool m_Darting = false;
		};

		// A sheet folded into something that walks. Struck, it folds away and opens behind who struck it.
		class Creaser final : public Walker
		{
		public:
			explicit Creaser(const Tiles& tiles) : Walker(32.0f, 0.7f, 1.5f), m_Tiles(tiles) { m_Pace = 1.4f; }
			Drop Leaves(Random& dice) const override { return dice.Chance(0.3f) ? Drop{ "soie_pli", 1 } : Drop{ "eclat_aurine", dice.Range(1, 2) }; }
			void Strike(float strength, const vec3& from) override { Creature::Strike(strength, from); m_Angry = 12.0f; if (m_Wait <= 0.0f) m_Folding = true; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float open = 1.0f - std::max(0.0f, m_Unfolding) / kUnfold, step = std::sin(Stride() * 5.0f);
				const vec3 light(0.97f, 0.88f, 0.94f), dark(0.70f, 0.52f, 0.78f);
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					for (int leg = 0; leg < 2; ++leg)
						out.push_back(Part(m_Tiles.Shell, { 0.20f * s * open, 0.32f, 0.22f - 0.44f * float(leg) + step * 0.12f * s * (leg ? -1.0f : 1.0f) }, { 0.015f, 0.34f, 0.10f }, dark, { step * 0.3f * s * (leg ? -1.0f : 1.0f), 0, 0.25f * s }));
					// Two leaves for a back, two for wings of paper.
					out.push_back(Part(m_Tiles.Shell, { 0.17f * s * open, 0.80f, 0 }, { 0.24f * open + 0.01f, 0.018f, 0.42f }, side > 0 ? light : light * 0.88f, { 0, 0, -0.75f * s * open }));
					out.push_back(Part(m_Tiles.Shell, { 0.34f * s * open, 1.05f + 0.05f * std::sin(m_Age * 3.0f), -0.15f }, { 0.26f * open + 0.01f, 0.014f, 0.24f }, m_Angry > 0.0f ? vec3(1.0f, 0.62f, 0.60f) : dark * 1.2f, { 0.2f, 0, 0.9f * s * open }));
				}
				out.push_back(Part(m_Tiles.Shell, { 0, 1.12f, 0.42f }, { 0.05f, 0.20f, 0.12f }, light, { 0.6f, 0, 0 }));
				out.push_back(Part(m_Tiles.Shell, { 0, 1.28f, 0.62f }, { 0.04f, 0.06f, 0.20f }, dark, { 0.25f, 0, 0 }));
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 1.32f, 0.56f }, { 0.055f, 0.025f, 0.03f }, { 1.0f, 0.90f, 0.55f });
				eye.Glow = 1.0f;
				out.push_back(eye);
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				m_Wait -= dt;
				m_Unfolding -= dt;
				m_Angry -= dt;
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(toward), yaw = std::atan2(toward.x, toward.z);
				if (m_Folding)
				{
					m_Folding = false;
					const vec3 there = senses.Player + vec3(std::sin(yaw), 0.1f, std::cos(yaw)) * 2.4f;
					const glm::ivec3 under = BlockAt(there - vec3(0.0f, 0.6f, 0.0f));
					if (senses.Where.IsLoaded(under) && senses.Where.TraitsAt(under).Solid && !m_Body.Overlaps(senses.Where, there))
					{
						m_Body.Position = there;
						m_Body.Velocity = vec3(0.0f);
						m_Unfolding = kUnfold;
						m_Wait = 2.5f;
						if (senses.Heard) senses.Heard(Sound::Throw, there);
					}
				}
				if (m_Unfolding > 0.0f) return;
				if (Bound) m_Angry = 1.0f;
				if (m_Angry <= 0.0f || !senses.Prey || distance > 22.0f) { Walker::Think(senses, dt); return; }
				Go(senses.Where, yaw, distance > 1.3f ? 4.3f : 0.0f, dt);
				if (distance < 1.8f && (m_Bite -= dt) <= 0.0f) { senses.Prey->Blow(m_Body.Position, 10.0f); m_Bite = 1.1f; }
			}

		private:
			static constexpr float kUnfold = 0.4f;
			Tiles m_Tiles;
			bool m_Folding = false;
			float m_Wait = 0.0f, m_Unfolding = 0.0f, m_Angry = 0.0f, m_Bite = 0.4f;
		};

		// What the Undersong and its voices share: it is out of reach while one still sings.
		struct Choir { int Singing = 0; bool Led = false; };

		// One voice: a hanging stone that circles whoever is near its centre.
		class Chorister final : public Creature
		{
		public:
			Chorister(const Tiles& tiles, std::shared_ptr<Choir> choir) : Creature(11.0f, 0.7f, 1.2f), m_Tiles(tiles), m_Choir(std::move(choir)), m_Turn(float(m_Choir->Singing++) * 2.094f) {}
			~Chorister() override { --m_Choir->Singing; }
			Drop Leaves(Random&) const override { return { "eclat_luminelle", 1 }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float hum = 0.5f + 0.5f * std::sin(m_Age * 6.0f + m_Turn);
				out.push_back(Part(m_Tiles.Slab, { 0, 0.62f, 0 }, { 0.30f, 0.48f, 0.11f }, { 0.48f, 0.56f, 0.78f }, { 0.12f * std::sin(m_Age * 2.0f), 0, 0.08f * std::sin(m_Age * 1.7f + m_Turn) }));
				for (int i = 0; i < 3; ++i)
				{
					BodyPart slit = Part(m_Tiles.Lamp, { 0, 0.40f + 0.22f * float(i), 0.12f }, { 0.20f - 0.04f * float(i), 0.022f + 0.02f * hum, 0.02f }, glm::mix(vec3(0.40f, 0.90f, 0.94f), vec3(1.0f, 0.90f, 0.70f), hum));
					slit.Glow = 1.0f;
					out.push_back(slit);
				}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			void Think(Senses& senses, float dt) override
			{
				if (!m_Choir->Led) { m_Vigour = 0.0f; return; }   // nothing left to sing
				const vec3 toward = senses.Player - m_Body.Position;
				const float around = m_Age * 1.15f + m_Turn, far = 3.1f + 1.3f * std::sin(m_Age * 0.9f + m_Turn);
				const vec3 goal = senses.Player + vec3(std::sin(around) * far, 0.35f + 0.3f * std::sin(m_Age * 1.6f + m_Turn), std::cos(around) * far);
				const vec3 gap = goal - m_Body.Position;
				const vec3 wanted = gap * std::min(2.5f, 5.5f / std::max(glm::length(gap), 0.01f));
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-4.0f * dt));
				TurnTo(std::atan2(toward.x, toward.z), 6.0f, dt);
				if (senses.Prey && (m_Rest -= dt) <= 0.0f && glm::length(toward) < 1.5f) { senses.Prey->Blow(m_Body.Position, 5.0f); m_Rest = 1.5f; }
			}

		private:
			Tiles m_Tiles;
			std::shared_ptr<Choir> m_Choir;
			float m_Turn, m_Rest = 1.0f;
		};

		// Great one of the deep: a mouth of rings that hangs in the dark and sings waves along the floor,
		// to be jumped over. Its three voices keep it from harm; once they are silent it falls, for a while.
		class Undersong final : public Creature
		{
		public:
			Undersong(const Tiles& tiles, std::shared_ptr<Choir> choir) : Creature(kWhole, 1.7f, 1.7f), m_Tiles(tiles), m_Choir(std::move(choir)) { m_Choir->Led = true; }
			~Undersong() override { m_Choir->Led = false; }
			Drop Leaves(Random& dice) const override { return { "voix_creuse", dice.Range(5, 7) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }

			void Strike(float strength, const vec3&) override
			{
				if (m_Down <= 0.0f) { m_Flash = 0.15f; return; }   // not a scratch
				m_Vigour -= strength;
				m_Flash = 1.0f;
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const bool down = m_Down > 0.0f;
				const float sing = glm::clamp(1.0f - m_Until / 0.8f, 0.0f, 1.0f);   // opens before each wave
				for (int ring = 0; ring < 4; ++ring)
					for (int i = 0; i < 6; ++i)
					{
						const float around = float(i) * 1.0472f + (down ? 0.0f : m_Age * (ring % 2 ? 0.8f : -0.6f)) + float(ring) * 0.4f;
						const float far = (0.38f + 0.16f * float(ring)) * (1.0f + 0.35f * sing);
						out.push_back(Part(m_Tiles.Shell, { std::sin(around) * far, 0.30f + 0.36f * float(ring) - (down ? 0.10f * float(ring) : 0.0f), std::cos(around) * far }, { 0.26f, 0.13f, 0.06f }, glm::mix(vec3(0.24f, 0.28f, 0.50f), vec3(0.46f, 0.72f, 0.82f), float(ring) / 3.0f), { down ? 0.5f : -0.25f * float(ring), around, 0 }));
					}
				BodyPart heart = Part(m_Tiles.Lamp, { 0, 0.75f, 0 }, vec3(0.24f + 0.10f * sing), down ? vec3(1.0f, 0.50f, 0.56f) : vec3(0.50f, 0.95f, 0.96f), { m_Age, m_Age * 0.7f, 0 });
				heart.Glow = 1.0f;
				out.push_back(heart);
				for (const Wave& wave : m_Waves)
					for (int i = 0; i < kPieces; ++i)
					{
						const float around = float(i) * 6.2831853f / float(kPieces);
						BodyPart piece = Part(m_Tiles.Lamp, vec3(0.0f), { wave.Wide * 3.14159f / float(kPieces) * 0.8f, 0.10f, 0.05f }, glm::mix(vec3(0.50f, 0.95f, 0.96f), vec3(0.30f, 0.34f, 0.60f), wave.Wide / kFar));
						piece.Center = wave.From + vec3(std::sin(around) * wave.Wide, 0.14f, std::cos(around) * wave.Wide);
						piece.Turn = glm::mat3(glm::rotate(glm::mat4(1.0f), around, vec3(0, 1, 0)));
						piece.Glow = 1.0f;
						out.push_back(piece);
					}
			}

		protected:
			float Gravity() const override { return m_Down > 0.0f ? 20.0f : 0.0f; }

			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(glm::vec2(toward.x, toward.z));
				// The waves go on whatever becomes of it.
				for (Wave& wave : m_Waves)
				{
					const float before = wave.Wide;
					wave.Wide += kSpeed * dt;
					const float away = glm::length(glm::vec2(senses.Player.x - wave.From.x, senses.Player.z - wave.From.z)), up = senses.Player.y - wave.From.y;
					if (senses.Prey && before < away && wave.Wide >= away && up > -1.0f && up < 0.45f) senses.Prey->Blow(wave.From, 16.0f);
				}
				std::erase_if(m_Waves, [](const Wave& wave) { return wave.Wide > kFar; });

				if (m_Down > 0.0f)
				{
					m_Body.Velocity.x = m_Body.Velocity.z = 0.0f;
					if ((m_Down -= dt) > 0.0f) return;
					Call(senses);
					return;
				}
				if (!m_Called) { Call(senses); return; }
				if (m_Choir->Singing <= 0 && (m_Hush += dt) > 0.3f)   // the voices have been silenced
				{
					m_Down = 6.5f;
					m_Hush = 0.0f;
					if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position);
					return;
				}
				// Hangs over the floor of whoever woke it, not far.
				int drop = 0;
				const glm::ivec3 under = BlockAt(senses.Player + vec3(0.0f, 0.05f, 0.0f));
				while (drop < 8 && !senses.Where.TraitsAt(under - glm::ivec3(0, drop + 1, 0)).Solid) ++drop;
				const float floor = float(under.y - drop);
				vec3 wanted(0.0f, glm::clamp((floor + 1.9f + 0.25f * std::sin(m_Age * 1.5f) - m_Body.Position.y) * 2.0f, -4.0f, 4.0f), 0.0f);
				if (distance > 7.0f) { wanted.x = toward.x / distance * 2.6f; wanted.z = toward.z / distance * 2.6f; }
				else if (distance < 3.5f && distance > 0.01f) { wanted.x = -toward.x / distance * 1.8f; wanted.z = -toward.z / distance * 1.8f; }
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-3.0f * dt));
				TurnTo(std::atan2(toward.x, toward.z), 2.0f, dt);
				if ((m_Until -= dt) <= 0.0f)
				{
					m_Until = 2.1f + 1.5f * Greatness();
					m_Waves.push_back({ vec3(m_Body.Position.x, floor, m_Body.Position.z), 0.5f });
					if (senses.Heard) senses.Heard(Sound::Bell, m_Body.Position);
				}
			}

		private:
			void Call(Senses& senses)
			{
				m_Called = true;
				if (senses.Calls) for (int i = 0; i < 3; ++i) senses.Calls->push_back({ "choriste", m_Body.Position + vec3(1.3f * std::sin(float(i) * 2.094f), 0.2f, 1.3f * std::cos(float(i) * 2.094f)) });
			}

			struct Wave { vec3 From; float Wide; };
			static constexpr float kWhole = 260.0f, kSpeed = 7.5f, kFar = 13.0f;
			static constexpr int kPieces = 28;
			Tiles m_Tiles;
			std::shared_ptr<Choir> m_Choir;
			std::vector<Wave> m_Waves;
			float m_Until = 3.0f, m_Down = 0.0f, m_Hush = 0.0f;
			bool m_Called = false;
		};

		// One of the Tierfolk: small, wide, under a stack of flat hats. Never far from its house.
		class Tierfolk : public Walker
		{
		public:
			Tierfolk(const Tiles& tiles, int look) : Walker(40.0f, 0.7f, 1.5f), m_Tiles(tiles), m_Look(look) { m_Pace = 1.0f; }
			Drop Leaves(Random&) const override { return {}; }
			bool Suffers() const override { return false; }
			Station Opens() const override { return Station::Errand; }
			void Strike(float, const vec3&) override { m_Flash = 0.4f; }

			void Build(std::vector<BodyPart>& out) const override
			{
				static const vec3 cloths[6] = { { 0.86f, 0.52f, 0.44f }, { 0.36f, 0.56f, 0.66f }, { 0.82f, 0.66f, 0.36f }, { 0.52f, 0.42f, 0.66f }, { 0.44f, 0.66f, 0.50f }, { 0.78f, 0.46f, 0.60f } };
				const vec3 cloth = cloths[m_Look % 6], trim = cloths[(m_Look + 2) % 6], skin(0.70f, 0.84f, 0.80f);
				const float step = std::sin(Stride() * 6.0f), nod = m_Near ? 0.03f * std::sin(m_Age * 5.0f) : 0.0f;
				for (int side = -1; side <= 1; side += 2)
				{
					const float s = float(side);
					out.push_back(Part(m_Tiles.Skin, { 0.13f * s, 0.10f, step * 0.11f * s }, { 0.09f, 0.10f, 0.12f }, trim * 0.6f));
					out.push_back(Part(m_Tiles.Skin, { 0.35f * s, 0.56f, 0.08f - step * 0.08f * s }, { 0.055f, 0.17f, 0.07f }, cloth * 0.85f, { m_Near && side > 0 ? -1.1f + 0.3f * std::sin(m_Age * 4.0f) : step * 0.3f * s, 0, 0.15f * s }));
				}
				out.push_back(Part(m_Tiles.Shell, { 0, 0.34f, 0 }, { 0.32f, 0.16f, 0.27f }, cloth));
				out.push_back(Part(m_Tiles.Shell, { 0, 0.62f, 0 }, { 0.26f, 0.15f, 0.22f }, glm::mix(cloth, trim, 0.35f)));
				out.push_back(Part(m_Tiles.Skin, { 0, 0.94f + nod, 0.03f }, { 0.23f, 0.17f, 0.20f }, skin));
				for (int side = -1; side <= 1; side += 2)
				{
					BodyPart eye = Part(m_Tiles.Lamp, { 0.10f * float(side), 0.96f + nod, 0.235f }, { 0.032f, std::fmod(m_Age + float(m_Look), 4.0f) < 0.12f ? 0.004f : 0.05f, 0.012f }, { 0.20f, 0.16f, 0.30f });
					out.push_back(eye);
				}
				for (int hat = 0; hat < 2 + m_Look % 3; ++hat)
				{
					const float up = float(hat);
					out.push_back(Part(m_Tiles.Slab, { 0.02f * std::sin(up * 2.0f + float(m_Look)), 1.16f + nod + 0.11f * up, 0 }, { 0.36f - 0.08f * up, 0.045f, 0.34f - 0.08f * up }, hat % 2 ? cloth * 1.1f : trim, { 0, 0.4f * up, 0 }));
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position, home = Home - m_Body.Position;
				m_Near = glm::length(toward) < 4.0f;
				if (m_Near)
				{
					TurnTo(std::atan2(toward.x, toward.z), 4.0f, dt);
					m_Body.Velocity.x = m_Body.Velocity.z = 0.0f;
				}
				else if (House >= 0 && glm::length(glm::vec2(home.x, home.z)) > m_Strays) Go(senses.Where, std::atan2(home.x, home.z), 1.8f, dt);
				else Walker::Think(senses, dt);
			}

		private:
			Tiles m_Tiles;
			int m_Look;
			bool m_Near = false;

		protected:
			float m_Strays = 9.0f;   // how far from its home
		};

		// One of them who came to live in a house of the player's, with things to trade.
		class Settler final : public Tierfolk
		{
		public:
			Settler(const Tiles& tiles, int look) : Tierfolk(tiles, look) { m_Strays = 3.5f; }
			Station Opens() const override { return Station::Barter; }
		};

		// One who keeps watch before its door: under a helmet, with a spear longer than itself.
		class Guard final : public Tierfolk
		{
		public:
			Guard(const Tiles& tiles, int look) : Tierfolk(tiles, look), m_Tiles(tiles) { m_Strays = 3.5f; }
			Station Opens() const override { return Station::Barter; }
			float Guards() const override { return 11.0f; }

			void Build(std::vector<BodyPart>& out) const override
			{
				Tierfolk::Build(out);
				const vec3 iron(0.72f, 0.72f, 0.80f), wood(0.62f, 0.42f, 0.32f);
				const float thrust = m_Thrust > 0.0f ? std::sin(m_Thrust * 3.14159f) : 0.0f;
				const float tilt = m_Fights ? 1.25f : 0.0f;
				const vec3 grip(0.42f, 0.62f, 0.16f + 0.45f * thrust), along(0.0f, std::cos(tilt), std::sin(tilt));
				out.push_back(Part(m_Tiles.Slab, grip + along * 0.25f, { 0.025f, 0.85f, 0.025f }, wood, { tilt, 0, 0 }));
				out.push_back(Part(m_Tiles.Slab, grip + along * 1.20f, { 0.055f, 0.14f, 0.03f }, iron * 1.2f, { tilt, 0, 0 }));
				out.push_back(Part(m_Tiles.Slab, { -0.42f, 0.56f, 0.20f }, { 0.05f, 0.22f, 0.18f }, iron * 0.8f, { 0, 0.25f, 0 }));
				out.push_back(Part(m_Tiles.Slab, { -0.475f, 0.56f, 0.22f }, { 0.02f, 0.08f, 0.07f }, { 0.95f, 0.66f, 0.36f }, { 0, 0.25f, 0 }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.62f, 0.02f }, { 0.28f, 0.13f, 0.24f }, iron * 0.9f));
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				m_Thrust = std::max(0.0f, m_Thrust - 2.5f * dt);
				m_Fights = senses.Foe != nullptr;
				if (!m_Fights) { Tierfolk::Think(senses, dt); return; }
				Attend(senses, dt);
				if (senses.Bites) { m_Thrust = 1.0f; m_Body.Velocity.y = std::min(m_Body.Velocity.y, 0.0f); }   // feet on the ground
			}

		private:
			Tiles m_Tiles;
			float m_Thrust = 0.0f;
			bool m_Fights = false;
		};

		// The Pedlar of beds: walks the terraces under a stack of drawers taller than itself, and stops for
		// whoever comes near. Blows do nothing to it.
		class Pedlar final : public Walker
		{
		public:
			explicit Pedlar(const Tiles& tiles) : Walker(40.0f, 0.8f, 2.0f), m_Tiles(tiles) { m_Pace = 1.1f; }
			Drop Leaves(Random&) const override { return {}; }
			bool Suffers() const override { return false; }
			Station Opens() const override { return Station::Trade; }
			void Strike(float, const vec3&) override { m_Flash = 0.4f; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 cloth(0.36f, 0.30f, 0.52f), wood(0.86f, 0.62f, 0.42f);
				const float step = std::sin(Stride() * 5.0f), sway = std::sin(m_Age * 1.4f) * 0.03f;
				for (int side = -1; side <= 1; side += 2) out.push_back(Part(m_Tiles.Skin, { 0.15f * float(side), 0.16f, step * 0.14f * float(side) }, { 0.08f, 0.16f, 0.10f }, cloth * 0.7f));
				for (int tier = 0; tier < 3; ++tier)   // a coat in three tiers
					out.push_back(Part(m_Tiles.Shell, { 0, 0.42f + 0.24f * float(tier), 0 }, { 0.36f - 0.06f * float(tier), 0.15f, 0.28f - 0.04f * float(tier) }, glm::mix(cloth, vec3(0.80f, 0.46f, 0.50f), float(tier) * 0.3f), { 0, sway * float(tier), 0 }));
				out.push_back(Part(m_Tiles.Skin, { 0, 1.14f, 0.05f }, { 0.17f, 0.14f, 0.16f }, { 0.62f, 0.78f, 0.74f }, { 0, 0.785f, 0 }));
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 1.16f, 0.26f }, { 0.10f, 0.025f, 0.03f }, { 1.0f, 0.86f, 0.50f });
				eye.Glow = 1.0f;
				out.push_back(eye);
				for (int drawer = 0; drawer < 5; ++drawer)
				{
					const float up = 0.62f + 0.27f * float(drawer), lean = sway * float(drawer);
					const bool open = drawer == 3 && m_Near;
					out.push_back(Part(m_Tiles.Slab, { lean, up, -0.42f }, { 0.34f - 0.02f * float(drawer % 2), 0.12f, 0.20f }, wood * (drawer % 2 ? 0.8f : 1.0f)));
					out.push_back(Part(m_Tiles.Lamp, { lean + (open ? 0.42f : 0.35f), up, -0.42f }, { open ? 0.10f : 0.02f, 0.03f, 0.05f }, { 0.62f, 0.95f, 0.90f }));
				}
				BodyPart lamp = Part(m_Tiles.Lamp, { sway * 6.0f, 2.08f, -0.30f }, vec3(0.09f), { 1.0f, 0.78f, 0.42f }, { 0, m_Age, 0 });
				lamp.Glow = 1.0f;
				out.push_back(lamp);
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				m_Near = glm::length(toward) < 6.0f;
				if (!m_Near) { Walker::Think(senses, dt); return; }
				TurnTo(std::atan2(toward.x, toward.z), 3.0f, dt);
				m_Body.Velocity.x = m_Body.Velocity.z = 0.0f;
			}

		private:
			Tiles m_Tiles;
			bool m_Near = false;
		};
	}

	std::vector<CreatureKind> MakeBestiary(TileSet& set)
	{
		const Tiles tiles{ set.Index("ecaille"), set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		std::vector<CreatureKind> kinds;
		const auto open = [](const Place& p) { return p.Sky > 0.9f && p.Night < 0.6f; };
		kinds.push_back({ "feuilletin", "Shalecoat", 7, 0.9f, 0.9f,
			[=](const Place& p) { return open(p) && p.Country != "Flutereed Marsh" && p.Country != "Coral Dunes"; },
			[tiles, n = 0]() mutable { return std::make_unique<Feuilletin>(tiles, 3 + n++ % 4); } });
		kinds.push_back({ "arpenteur", "Dishwalker", 4, 0.9f, 2.7f,
			[=](const Place& p) { return open(p) && (p.Country == "Flutereed Marsh" || p.Country == "Coral Dunes" || p.Country == "Coral Scrub" || p.Country == "Salt Pans"); },
			[tiles] { return std::make_unique<Arpenteur>(tiles); } });
		kinds.push_back({ "lucine", "Driftwick", 5, 0.4f, 2.0f,
			[](const Place& p) { return p.Sky > 0.5f && p.Night > 0.6f; }, [tiles] { return std::make_unique<Lucine>(tiles); } });
		kinds.push_back({ "grisou", "Chillcairn", 5, 0.8f, 1.3f,
			[](const Place& p) { return p.Lamp < 0.2f && (p.Sky < 0.15f || p.Night > 0.8f); }, [tiles] { return std::make_unique<Grisou>(tiles); } });
		kinds.push_back({ "morterrain", "The Overburden", 1, 2.6f, 3.4f,
			[](const Place&) { return false; }, [tiles] { return std::make_unique<Overburden>(tiles); }, 0, "cloche" });   // only when called
		kinds.push_back({ "voilier", "Skimmer", 4, 1.0f, 1.0f, [](const Place& p) { return p.Sky > 0.5f; }, [tiles] { return std::make_unique<Skimmer>(tiles); }, 1 });
		kinds.push_back({ "long_pli", "The Long Fold", 1, 2.0f, 2.0f, [](const Place&) { return false; }, [tiles] { return std::make_unique<LongFold>(tiles); }, 1, "cloche_haute" });
		kinds.push_back({ "colporteur", "Trader", 1, 0.8f, 2.0f, open, [tiles] { return std::make_unique<Pedlar>(tiles); }, 0, "", 0.04f });
		kinds.push_back({ "veilleur", "Coursewarden", 0, 0.95f, 1.9f, [](const Place&) { return false; }, [tiles] { return std::make_unique<Coursewarden>(tiles); } });   // only around a reliquary
		kinds.push_back({ "esquille", "Splinterling", 3, 0.5f, 0.5f, [](const Place& p) { return p.Sky < 0.1f && p.Lamp < 0.6f; }, [tiles] { return std::make_unique<Splinterling>(tiles); }, 0, "", 0.5f });
		kinds.push_back({ "plieuse", "Creaser", 2, 0.7f, 1.5f, [](const Place& p) { return p.Sky > 0.5f; }, [tiles] { return std::make_unique<Creaser>(tiles); }, 1, "", 0.4f });
		const auto choir = std::make_shared<Choir>();
		kinds.push_back({ "sous_chant", "The Undersong", 1, 1.7f, 1.7f, [](const Place&) { return false; }, [tiles, choir] { return std::make_unique<Undersong>(tiles, choir); }, 0, "cloche_aveugle", 1.0f, float(kSeaLevel - 6) });
		kinds.push_back({ "choriste", "Chorister", 3, 0.7f, 1.2f, [](const Place&) { return false; }, [tiles, choir] { return std::make_unique<Chorister>(tiles, choir); } });
		kinds.push_back({ "tierfolk", "Tierfolk", 0, 0.7f, 1.5f, [](const Place&) { return false; }, [tiles, n = 0]() mutable { return std::make_unique<Tierfolk>(tiles, n++); } });   // in their hamlets (GameSession::Settle)
		kinds.push_back({ "locataire", "Settler", 0, 0.7f, 1.5f, [](const Place&) { return false; }, [tiles, n = 0]() mutable { return std::make_unique<Settler>(tiles, n++); } });   // in the player's houses (Session/Lodgings)
		kinds.push_back({ "garde", "Guard", 0, 0.7f, 1.5f, [](const Place&) { return false; }, [tiles, n = 0]() mutable { return std::make_unique<Guard>(tiles, n++); } });
		AddFarKinds(kinds, set);
		AddCasters(kinds, set);
		AddWaningCrown(kinds, set);
		AddOldGeode(kinds, set);
		AddRaiders(kinds, set);
		AddKilnKinds(kinds, set);
		AddUnfired(kinds, set);
		AddSeaKinds(kinds, set);
		AddReefKinds(kinds, set);
		AddHollowKinds(kinds, set);
		AddNightKinds(kinds, set);
		AddHeightKinds(kinds, set);
		for (CreatureKind& kind : kinds) if (kind.Key == "grisou") kind.Hostile = true;
		return kinds;
	}
}
