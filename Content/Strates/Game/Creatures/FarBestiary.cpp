#include "Bestiary.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/World/World.h>

namespace Strates
{
	// Those of the far countries.
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Shell, Skin, Slab, Lamp, Crystal; };

		float Across(const vec3& gap) { return glm::length(glm::vec2(gap.x, gap.z)); }

		// Cinder Barrens. Eats ash and keeps the fire going in the oven on its back.
		class Kilnback final : public Walker
		{
		public:
			explicit Kilnback(const Tiles& tiles) : Walker(20.0f, 1.2f, 1.4f), m_Tiles(tiles) { m_Pace = 1.0f; m_Flight = 4.0f; }
			Drop Leaves(Random& dice) const override { return { "ecaille_braise", dice.Range(1, 3) }; }
			bool Fireproof() const override { return true; }
			const char* Craves() const override { return "fleur_cendre"; }
			const char* Sheds() const override { return "eclat_braisite"; }
			float Saddle() const override { return 1.30f; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 hide(0.44f, 0.36f, 0.42f);
				const float draw = 0.5f + 0.5f * std::sin(m_Age * 1.6f);   // it breathes through the oven
				out.push_back(Part(m_Tiles.Skin, { 0, 0.62f, 0 }, { 0.44f, 0.22f, 0.66f }, hide));
				BodyPart fire = Part(m_Tiles.Lamp, { 0, 0.98f, -0.12f }, { 0.27f, 0.12f, 0.37f }, glm::mix(vec3(0.90f, 0.30f, 0.12f), vec3(1.0f, 0.74f, 0.30f), draw));
				fire.Glow = 0.9f;
				out.push_back(fire);
				for (int i = 0; i < 4; ++i)   // the staves of the oven, and light between them
					for (int side = -1; side <= 1; side += 2)
						out.push_back(Part(m_Tiles.Slab, { 0.33f * float(side), 1.0f, 0.26f - 0.25f * float(i) }, { 0.06f, 0.20f + 0.02f * draw, 0.09f }, vec3(0.56f, 0.44f, 0.46f), { 0, 0, 0.30f * float(side) }));
				out.push_back(Part(m_Tiles.Slab, { 0, 1.24f + 0.03f * draw, -0.12f }, { 0.24f, 0.05f, 0.42f }, vec3(0.62f, 0.48f, 0.48f)));
				const float nod = std::sin(m_Age * 0.8f) * 0.06f;
				out.push_back(Part(m_Tiles.Skin, { 0, 0.56f + nod, 0.82f }, { 0.24f, 0.17f, 0.22f }, hide * 1.2f, { 0.25f + nod, 0, 0 }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.42f + nod, 1.02f }, { 0.30f, 0.06f, 0.10f }, vec3(0.70f, 0.58f, 0.56f), { 0.4f, 0, 0 }));   // the shovel it eats with
				for (int side = -1; side <= 1; side += 2)
				{
					BodyPart eye = Part(m_Tiles.Lamp, { 0.24f * float(side), 0.64f + nod, 0.88f }, vec3(0.035f), { 1.0f, 0.72f, 0.36f });
					eye.Glow = 0.9f;
					out.push_back(eye);
					for (int leg = 0; leg < 2; ++leg)
					{
						const float swing = std::sin(Stride() * 3.4f + float(leg) * 3.14f + (side > 0 ? 1.57f : 0.0f));
						out.push_back(Part(m_Tiles.Slab, { 0.33f * float(side), 0.21f + std::max(0.0f, swing) * 0.06f, 0.42f - 0.84f * float(leg) + swing * 0.09f }, { 0.12f, 0.21f, 0.12f }, hide * 0.75f));
					}
				}
			}

		private:
			Tiles m_Tiles;
		};

		// Shiver Fields. A sled of fur and ice: it backs up, then slides straight ahead. A wall stuns it.
		class Sleetling final : public Walker
		{
		public:
			explicit Sleetling(const Tiles& tiles) : Walker(28.0f, 0.9f, 0.8f), m_Tiles(tiles) { m_Pace = 1.1f; }
			Drop Leaves(Random& dice) const override { return { "fourrure_givre", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 fur(0.86f, 0.92f, 1.0f);
				const bool winds = m_State == State::Winding, dizzy = m_State == State::Dizzy;
				const float shake = winds ? 0.03f * std::sin(m_Age * 40.0f) : 0.0f, tilt = dizzy ? 0.16f * std::sin(m_Age * 5.0f) : winds ? -0.18f : 0.0f;
				for (int i = 0; i < 4; ++i)   // tufts, thicker in the middle
				{
					const float s = float(i) - 1.5f;
					out.push_back(Part(m_Tiles.Skin, { shake, 0.40f, -0.24f * s }, { 0.36f - 0.05f * std::abs(s), 0.24f - 0.04f * std::abs(s), 0.15f }, i % 2 ? fur : fur * 0.88f, { tilt, 0, tilt * 0.5f }));
				}
				for (int side = -1; side <= 1; side += 2)
				{
					out.push_back(Part(m_Tiles.Slab, { 0.32f * float(side), 0.08f, 0.04f }, { 0.05f, 0.06f, 0.60f }, { 0.62f, 0.84f, 1.0f }));   // its runners
					out.push_back(Part(m_Tiles.Slab, { 0.32f * float(side), 0.20f, 0.66f }, { 0.05f, 0.05f, 0.16f }, { 0.62f, 0.84f, 1.0f }, { -0.9f, 0, 0 }));
					BodyPart eye = Part(m_Tiles.Lamp, { 0.15f * float(side) + shake, 0.46f, 0.50f }, vec3(dizzy ? 0.03f : 0.05f), winds || m_State == State::Sliding ? vec3(1.0f, 0.40f, 0.42f) : vec3(0.30f, 0.62f, 0.95f));
					eye.Glow = 1.0f;
					out.push_back(eye);
				}
				out.push_back(Part(m_Tiles.Shell, { shake, 0.36f, 0.60f }, { 0.22f, 0.12f, 0.07f }, { 0.74f, 0.90f, 1.0f }, { -0.4f + tilt, 0, 0 }));   // the brow it strikes with
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = Across(toward), yaw = std::atan2(toward.x, toward.z);
				m_Until -= dt;
				switch (m_State)
				{
				case State::Calm:
					if (!senses.Prey || distance > 15.0f || std::abs(toward.y) > 4.0f) { Walker::Think(senses, dt); return; }
					Go(senses.Where, yaw, distance > 8.0f ? 3.2f : 0.0f, dt);
					if (distance < 9.0f && m_Until <= 0.0f && std::abs(std::remainder(yaw - Yaw, 6.2831853f)) < 0.2f) { m_State = State::Winding; m_Until = 0.8f; }
					return;
				case State::Winding:   // the way is chosen now: one step aside is enough
					m_Body.Velocity.x = -std::sin(Yaw) * 0.8f;
					m_Body.Velocity.z = -std::cos(Yaw) * 0.8f;
					if (m_Until > 0.0f) return;
					m_State = State::Sliding;
					m_Until = 1.2f;
					m_Struck = false;
					m_Body.Velocity = vec3(std::sin(Yaw), 0.0f, std::cos(Yaw)) * kSlide;
					if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position);
					return;
				case State::Sliding:
					if (Across(m_Body.Velocity) < kSlide * 0.6f) { m_State = State::Dizzy; m_Until = 3.0f; if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position); return; }
					m_Body.Velocity.x = std::sin(Yaw) * kSlide;
					m_Body.Velocity.z = std::cos(Yaw) * kSlide;
					if (!m_Struck && senses.Prey && distance < 1.2f && std::abs(toward.y) < 1.0f) { m_Struck = true; senses.Prey->Blow(m_Body.Position, 13.0f); senses.Prey->Chill(12.0f); }
					if (m_Until <= 0.0f) { m_State = State::Calm; m_Until = 1.6f; }
					return;
				case State::Dizzy:
					m_Body.Velocity.x = m_Body.Velocity.z = 0.0f;
					if (m_Until <= 0.0f) { m_State = State::Calm; m_Until = 0.8f; }
					return;
				}
			}

		private:
			enum class State { Calm, Winding, Sliding, Dizzy };
			static constexpr float kSlide = 11.0f;
			Tiles m_Tiles;
			State m_State = State::Calm;
			float m_Until = 1.0f;
			bool m_Struck = false;
		};

		// Parasol Wood. Drifts under its own parasol; the spores that fall from it warm whoever stands below.
		class Puffdrift final : public Creature
		{
		public:
			explicit Puffdrift(const Tiles& tiles) : Creature(8.0f, 0.9f, 0.9f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "spore_douce", dice.Range(2, 4) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float puff = 0.5f + 0.5f * std::sin(m_Age * 1.5f);
				for (int ring = 0; ring < 3; ++ring)
				{
					const float wide = (0.52f - 0.15f * float(ring)) * (0.94f + 0.10f * puff);
					out.push_back(Part(ring % 2 ? m_Tiles.Shell : m_Tiles.Skin, { 0, 0.62f + 0.10f * float(ring), 0 }, { wide, 0.055f, wide }, glm::mix(vec3(0.34f, 0.74f, 0.72f), vec3(0.90f, 0.84f, 0.98f), float(ring) / 2.0f), { 0, 0.785f * float(ring) + 0.1f * m_Age, 0 }));
				}
				BodyPart heart = Part(m_Tiles.Lamp, { 0, 0.46f, 0 }, vec3(0.10f + 0.02f * puff), { 0.56f, 1.0f, 0.82f }, { m_Age * 0.5f, m_Age * 0.7f, 0 });
				heart.Glow = 0.9f;
				out.push_back(heart);
				for (int i = 0; i < 5; ++i)
				{
					const float around = float(i) * 1.2566f + 0.1f * m_Age;
					out.push_back(Part(m_Tiles.Skin, { std::sin(around) * 0.26f, 0.32f, std::cos(around) * 0.26f }, { 0.018f, 0.26f, 0.018f }, { 0.80f, 0.70f, 0.92f }, { 0.25f * std::sin(m_Age * 1.5f + float(i)), 0, 0.15f }));
				}
				for (int i = 0; i < 6; ++i)   // what falls from it
				{
					const float fall = glm::fract(m_Age * 0.35f + float(i) * 0.17f), around = float(i) * 2.4f;
					BodyPart spore = Part(m_Tiles.Lamp, { std::sin(around) * 0.42f, 0.5f - 2.2f * fall, std::cos(around) * 0.42f }, vec3(0.022f * (1.0f - fall)), { 0.80f, 1.0f, 0.72f });
					spore.Glow = 0.9f;
					out.push_back(spore);
				}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			void Think(Senses& senses, float dt) override
			{
				if ((m_Until -= dt) <= 0.0f) { m_Until = 4.0f + 4.0f * senses.Dice.Unit(); m_Heading = senses.Dice.Unit() * 6.28f; }
				int ground = 0;
				const glm::ivec3 at = BlockAt(m_Body.Position);
				while (ground < 6 && !senses.Where.TraitsAt(at - glm::ivec3(0, ground, 0)).Solid && !senses.Where.TraitsAt(at - glm::ivec3(0, ground, 0)).Fluid) ++ground;
				const vec3 wanted(std::sin(m_Heading) * 0.5f, (3.0f - float(ground)) * 0.5f + 0.3f * std::sin(m_Age * 1.5f), std::cos(m_Heading) * 0.5f);
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-1.5f * dt));
				const vec3 below = m_Body.Position - senses.Player;
				if (senses.Prey && Across(below) < 1.8f && below.y > 0.0f && below.y < 5.0f) senses.Prey->Feed(6.0f * dt, 1.5f * dt);
			}

		private:
			Tiles m_Tiles;
			float m_Until = 0.0f, m_Heading = 0.0f;
		};

		// Salt Pans. Stands among the crystals as one of them, until someone comes near.
		class Saltling final : public Walker
		{
		public:
			explicit Saltling(const Tiles& tiles) : Walker(26.0f, 0.8f, 1.1f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "eclat_sel", dice.Range(2, 4) }; }
			void Strike(float strength, const vec3& from) override { Creature::Strike(strength, from); m_Awake = kStays; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float up = m_Open;
				const vec3 pink(0.97f, 0.82f, 0.86f);
				for (int i = 0; i < 5; ++i)
				{
					const float around = float(i) * 1.2566f, tall = 0.34f + 0.10f * float((i * 2) % 5);
					BodyPart crystal = Part(m_Tiles.Crystal, { std::sin(around) * 0.20f, 0.30f * up + tall, std::cos(around) * 0.20f }, { 0.13f, tall, 0.13f }, i % 2 ? vec3(1.0f) : vec3(0.92f), { 0.22f * std::cos(around) * (1.0f + up), around, -0.22f * std::sin(around) * (1.0f + up) });   // of what stands around, and as bright
					crystal.Glow = 0.35f;
					out.push_back(crystal);
				}
				if (up < 0.05f) return;   // only a crystal
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 0.44f, 0.30f }, vec3(0.09f * up), { 1.0f, 0.36f, 0.52f }, { m_Age, 0, m_Age });
				eye.Glow = 1.0f;
				out.push_back(eye);
				for (int side = -1; side <= 1; side += 2)
					for (int leg = 0; leg < 3; ++leg)
					{
						const float swing = std::sin(Stride() * 5.0f + float(leg) * 2.1f + (side > 0 ? 3.14f : 0.0f));
						out.push_back(Part(m_Tiles.Slab, { 0.40f * float(side) * up, 0.18f * up, 0.24f - 0.24f * float(leg) + 0.07f * swing }, { 0.20f * up, 0.035f, 0.035f }, pink * 0.8f, { 0, 0, 0.7f * float(side) }));
					}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = glm::length(toward);
				if (senses.Prey && distance < (m_Awake > 0.0f ? 14.0f : 3.6f)) m_Awake = kStays;
				m_Awake = std::max(0.0f, m_Awake - dt);
				m_Open += ((m_Awake > 0.0f ? 1.0f : 0.0f) - m_Open) * (1.0f - std::exp(-7.0f * dt));
				m_Rest -= dt;
				if (m_Awake <= 0.0f || m_Open < 0.8f || !senses.Prey) { m_Body.Velocity.x = m_Body.Velocity.z = 0.0f; return; }
				Go(senses.Where, std::atan2(toward.x, toward.z), distance > 1.2f ? 3.3f : 0.0f, dt);
				if (distance < 1.6f && m_Rest <= 0.0f) { senses.Prey->Blow(m_Body.Position, 10.0f); m_Rest = 1.3f; }
			}

		private:
			static constexpr float kStays = 6.0f;
			Tiles m_Tiles;
			float m_Awake = 0.0f, m_Open = 0.0f, m_Rest = 0.0f;
		};

		// The great one of the Barrens: a fire no water ever put out. It walks after whoever is there and calls
		// the ground's fire up under their feet. Its shell turns blows aside; only its own fire cracks it:
		// bring it onto a mark, and leave in time.
		class Quenchless final : public Creature
		{
		public:
			explicit Quenchless(const Tiles& tiles) : Creature(kWhole, 2.0f, 3.2f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "noyau_ardent", dice.Range(6, 8) }; }
			float Greatness() const override { return std::max(0.0f, m_Vigour / kWhole); }

			void Strike(float strength, const vec3&) override
			{
				m_Vigour -= strength * (m_Cracked > 0.0f ? 1.0f : 0.1f);
				m_Flash = m_Cracked > 0.0f ? 1.0f : 0.2f;
			}

			void Build(std::vector<BodyPart>& out) const override
			{
				const float open = glm::clamp(m_Cracked * 2.0f, 0.0f, 1.0f), beat = 0.5f + 0.5f * std::sin(m_Age * 5.0f);
				const vec3 stone(0.30f, 0.28f, 0.38f), ember = glm::mix(vec3(0.92f, 0.28f, 0.10f), vec3(1.0f, 0.80f, 0.34f), beat);
				BodyPart fire = Part(m_Tiles.Lamp, { 0, 1.55f, 0 }, { 0.46f, 1.05f, 0.46f }, open > 0.0f ? vec3(1.0f, 0.90f, 0.62f) : ember, { 0, m_Age * 0.5f, 0 });
				fire.Glow = 1.0f;
				out.push_back(fire);
				// Six-sided columns stand around it, and fall outwards when it cracks.
				for (int i = 0; i < 8; ++i)
				{
					const float around = float(i) * 0.7854f, tall = 1.15f + 0.32f * float((i * 3) % 4), far = 0.72f + 0.30f * open;
					for (int half = 0; half < 2; ++half)
						out.push_back(Part(m_Tiles.Slab, { std::sin(around) * far, tall + 0.10f, std::cos(around) * far }, { 0.24f, tall, 0.15f }, stone * (i % 2 ? 1.25f : 1.0f), { 0.24f * open, around + (half ? 0.785f : 0.0f), 0 }));
				}
				for (int i = 0; i < 6; ++i)   // a crown of embers
				{
					const float around = float(i) * 1.0472f - m_Age * 1.3f;
					BodyPart spark = Part(m_Tiles.Lamp, { std::sin(around) * 0.75f, 3.1f + 0.12f * std::sin(m_Age * 3.0f + float(i)), std::cos(around) * 0.75f }, vec3(0.09f), ember, { m_Age, around, 0 });
					spark.Glow = 1.0f;
					out.push_back(spark);
				}
				for (const Mark& mark : m_Marks)
				{
					const bool up = mark.Age >= kWarning;
					const float share = std::min(1.0f, mark.Age / kWarning);
					for (int i = 0; i < 14; ++i)
					{
						// A ring that closes on its middle, then a burst.
						const float around = float(i) * 0.4488f, far = up ? kWide * glm::fract(float(i) * 0.37f) : kWide;
						BodyPart piece = Part(m_Tiles.Lamp, vec3(0.0f), up ? vec3(0.13f, 0.9f, 0.13f) : vec3(0.36f, 0.04f, 0.06f + 0.10f * share), up ? vec3(1.0f, 0.78f, 0.34f) : glm::mix(vec3(0.70f, 0.20f, 0.12f), vec3(1.0f, 0.62f, 0.22f), share));
						piece.Center = mark.At + vec3(std::sin(around) * far, up ? 0.9f : 0.06f, std::cos(around) * far);
						piece.Turn = glm::mat3(glm::rotate(glm::mat4(1.0f), around, vec3(0, 1, 0)));
						piece.Glow = 1.0f;
						out.push_back(piece);
					}
					if (up) continue;
					BodyPart middle = Part(m_Tiles.Lamp, vec3(0.0f), { kWide * 0.62f * share, 0.02f, kWide * 0.62f * share }, { 0.86f, 0.34f, 0.14f });
					middle.Center = mark.At + vec3(0.0f, 0.04f, 0.0f);
					middle.Turn = glm::mat3(1.0f);
					middle.Glow = 0.8f;
					out.push_back(middle);
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float distance = Across(toward);
				for (Mark& mark : m_Marks)
				{
					const bool before = mark.Age < kWarning;
					mark.Age += dt;
					if (!before || mark.Age < kWarning) continue;
					if (senses.Heard) senses.Heard(Sound::Slam, mark.At);
					const vec3 away = senses.Player - mark.At;
					if (senses.Prey && Across(away) < kWide && away.y > -1.0f && away.y < 1.8f) senses.Prey->Blow(mark.At, 18.0f);
					if (m_Cracked <= 0.0f && Across(m_Body.Position - mark.At) < kWide + 0.8f && std::abs(m_Body.Position.y - mark.At.y) < 2.5f) { m_Cracked = 4.5f; m_Until = 1.2f; }
				}
				std::erase_if(m_Marks, [](const Mark& mark) { return mark.Age > kWarning + 0.35f; });

				vec3& velocity = m_Body.Velocity;
				if (m_Cracked > 0.0f)
				{
					m_Cracked -= dt;
					velocity.x = velocity.z = 0.0f;
					Yield(toward, distance);
					return;
				}
				TurnTo(std::atan2(toward.x, toward.z), 1.8f, dt);
				const float speed = distance > kNear ? 2.6f + 1.2f * (1.0f - Greatness()) : 0.0f;
				const vec3 way = distance > 0.01f ? vec3(toward.x, 0.0f, toward.z) / distance : vec3(0.0f);
				velocity.x += (way.x * speed - velocity.x) * std::min(1.0f, 5.0f * dt);
				velocity.z += (way.z * speed - velocity.z) * std::min(1.0f, 5.0f * dt);
				Yield(toward, distance);
				if (m_Body.OnGround() && speed > 0.0f && senses.Where.TraitsAt(BlockAt(m_Body.Position + way * 1.5f + vec3(0.0f, 0.3f, 0.0f))).Solid) velocity.y = 9.0f;
				if (senses.Prey && distance < kNear + 0.3f && std::abs(toward.y) < 3.0f && (m_Grip -= dt) <= 0.0f) { senses.Prey->Blow(m_Body.Position, 5.0f); m_Grip = 1.2f; }
				if ((m_Until -= dt) > 0.0f || distance > 18.0f) return;
				m_Until = 1.5f + 1.1f * Greatness();
				Call(senses, senses.Player);
				if (Greatness() < 0.5f)   // on both sides too
					for (int side = -1; side <= 1; side += 2) Call(senses, senses.Player + vec3(-way.z, 0.0f, way.x) * 3.6f * float(side));
			}

		private:
			struct Mark { vec3 At; float Age = 0.0f; };

			// Wide as it is, it would hide everything from closer.
			void Yield(const vec3& toward, float distance)
			{
				if (distance >= kNear - 0.3f || distance < 0.01f) return;
				m_Body.Velocity.x = -toward.x / distance * 4.0f;
				m_Body.Velocity.z = -toward.z / distance * 4.0f;
			}

			void Call(Senses& senses, const vec3& at)
			{
				glm::ivec3 ground = BlockAt(at + vec3(0.0f, 0.1f, 0.0f));
				for (int i = 0; i < 2 && senses.Where.TraitsAt(ground).Solid; ++i) ++ground.y;
				for (int i = 0; i < 6 && !senses.Where.TraitsAt(ground - glm::ivec3(0, 1, 0)).Solid; ++i) --ground.y;
				m_Marks.push_back({ vec3(at.x, float(ground.y), at.z) });
			}

			static constexpr float kWhole = 560.0f, kWarning = 1.1f, kWide = 1.9f, kNear = 2.7f;
			Tiles m_Tiles;
			std::vector<Mark> m_Marks;
			float m_Until = 2.5f, m_Cracked = 0.0f, m_Grip = 0.0f;
		};
	}

	void AddFarKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("ecaille"), set.Index("peau"), set.Index("dalle"), set.Index("lueur"), set.Index("cristal_sel") };
		const auto in = [](const char* country) { return [country](const Place& p) { return p.Sky > 0.8f && p.Country == country; }; };
		kinds.push_back({ "fournel", "Kilnback", 4, 1.2f, 1.4f, in("Cinder Barrens"), [tiles] { return std::make_unique<Kilnback>(tiles); } });
		kinds.push_back({ "glissegivre", "Sleetling", 3, 0.9f, 0.8f, in("Shiver Fields"), [tiles] { return std::make_unique<Sleetling>(tiles); }, 0, "", 0.6f });
		kinds.push_back({ "derivelle", "Puffdrift", 5, 0.9f, 3.0f, in("Parasol Wood"), [tiles] { return std::make_unique<Puffdrift>(tiles); } });
		kinds.push_back({ "salin", "Saltling", 4, 0.8f, 1.1f, in("Salt Pans"), [tiles] { return std::make_unique<Saltling>(tiles); }, 0, "", 0.7f });
		kinds.push_back({ "inextinguible", "The Quenchless", 1, 2.0f, 3.2f, [](const Place&) { return false; }, [tiles] { return std::make_unique<Quenchless>(tiles); }, 0, "cloche_ardente" });
	}
}
