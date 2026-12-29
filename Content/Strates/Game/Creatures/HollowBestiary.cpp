#include "Bestiary.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	// Those of the great rooms under the ground.
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Skin, Shell, Slab, Lamp; };

		// Four pale wings around a light. Goes from cap to cap and minds nobody.
		class Gloamwing final : public Creature
		{
		public:
			explicit Gloamwing(const Tiles& tiles) : Creature(5.0f, 0.5f, 0.5f), m_Tiles(tiles) {}
			Drop Leaves(Random&) const override { return { "eclat_luminelle", 1 }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float beat = std::sin(m_Age * 11.0f);
				BodyPart body = Part(m_Tiles.Lamp, { 0, 0.25f, 0 }, { 0.05f, 0.05f, 0.16f }, { 0.60f, 1.0f, 0.86f });
				body.Glow = 1.0f;
				out.push_back(body);
				for (const float side : { -1.0f, 1.0f })
					for (int pair = 0; pair < 2; ++pair)
					{
						const float lift = (pair ? -0.6f : 0.8f) * beat, half = pair ? 0.13f : 0.19f;
						BodyPart wing = Part(m_Tiles.Shell, { side * std::cos(lift) * (half + 0.04f), 0.27f + std::sin(lift) * half, pair ? -0.13f : 0.08f }, { half, 0.010f, pair ? 0.09f : 0.13f }, pair ? vec3(0.70f, 0.62f, 1.0f) : vec3(0.62f, 0.86f, 1.0f), { 0, 0, side * lift });
						wing.Glow = 0.45f;
						out.push_back(wing);
					}
			}

		protected:
			float Gravity() const override { return 0.0f; }
			void Think(Senses& senses, float dt) override
			{
				const vec3 away = m_Body.Position - senses.Player;
				if ((m_Until -= dt) <= 0.0f) { m_Until = 1.0f + 2.0f * senses.Dice.Unit(); m_Heading += 2.6f * (senses.Dice.Unit() - 0.5f); m_Rise = 1.6f * (senses.Dice.Unit() - 0.5f); }
				vec3 wanted(std::sin(m_Heading) * 1.7f, m_Rise + 0.5f * std::sin(m_Age * 3.0f), std::cos(m_Heading) * 1.7f);
				if (glm::length(away) < 2.0f) wanted = glm::normalize(away + vec3(1e-3f)) * 3.0f;
				const vec3 ahead = m_Body.Position + vec3(0.0f, 0.25f, 0.0f) + glm::normalize(wanted + vec3(1e-3f)) * 0.9f;
				if (const BlockTraits& there = senses.Where.TraitsAt(BlockAt(ahead)); there.Solid || there.Fluid) { m_Heading += 2.2f; m_Rise = there.Fluid ? 1.2f : -m_Rise; m_Until = 0.8f; }
				m_Body.Velocity += (wanted - m_Body.Velocity) * (1.0f - std::exp(-4.0f * dt));
				TurnTo(std::atan2(wanted.x, wanted.z), 6.0f, dt);
			}

		private:
			Tiles m_Tiles;
			float m_Until = 0.0f, m_Heading = 0.0f, m_Rise = 0.0f;
		};

		// Slow, and crystals grow on it. What it likes are Glowcaps.
		class Gemback final : public Walker
		{
		public:
			explicit Gemback(const Tiles& tiles) : Walker(20.0f, 0.95f, 0.8f), m_Tiles(tiles) { m_Pace = 0.6f; m_Flight = 1.8f; }
			Drop Leaves(Random& dice) const override { return { "eclat_creux", dice.Range(1, 3) }; }
			const char* Craves() const override { return "chapeau"; }
			const char* Sheds() const override { return "eclat_creux"; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 skin(0.52f, 0.44f, 0.66f), gem(0.52f, 0.86f, 1.0f);
				const float pull = 0.5f + 0.5f * std::sin(Stride() * 6.0f);
				out.push_back(Part(m_Tiles.Skin, { 0, 0.12f, 0.02f * pull }, { 0.30f, 0.11f, 0.52f + 0.05f * pull }, skin));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.36f, -0.08f }, { 0.38f, 0.16f, 0.38f }, skin * 0.75f));
				const vec3 at[5] = { { 0.0f, 0.66f, -0.10f }, { 0.20f, 0.58f, 0.06f }, { -0.22f, 0.57f, -0.02f }, { 0.13f, 0.56f, -0.30f }, { -0.12f, 0.55f, -0.32f } };
				for (int i = 0; i < 5; ++i)
				{
					BodyPart point = Part(m_Tiles.Shell, at[i], { 0.055f, 0.20f - 0.022f * float(i), 0.055f }, i % 2 ? vec3(0.76f, 0.62f, 1.0f) : gem, { at[i].z * 1.4f, 0.6f * float(i), -at[i].x * 1.6f });
					point.Glow = 0.65f + 0.2f * std::sin(m_Age * 1.5f + float(i));
					out.push_back(point);
				}
				for (const float side : { -1.0f, 1.0f })
				{
					const float feel = 0.15f * std::sin(m_Age * 1.7f + side);
					out.push_back(Part(m_Tiles.Skin, { side * 0.12f, 0.34f, 0.46f }, { 0.022f, 0.15f, 0.022f }, skin * 1.25f, { 0.35f + feel, 0, side * -0.25f }));
					out.push_back(Part(m_Tiles.Lamp, { side * 0.155f, 0.49f, 0.51f + 0.1f * feel }, vec3(0.038f), { 0.14f, 0.10f, 0.20f }));
				}
			}

		private:
			Tiles m_Tiles;
		};

		// Sleeps in an old skull among the great bones: from afar, one more bone. Who comes near wakes it: it goes round
		// sideways, lifts its claws (that is the time to step aside), then runs straight ahead.
		class Bonepicker final : public Walker
		{
		public:
			explicit Bonepicker(const Tiles& tiles) : Walker(24.0f, 0.9f, 0.8f), m_Tiles(tiles) { m_Pace = 1.1f; }
			Drop Leaves(Random& dice) const override { return dice.Chance(0.35f) ? Drop{ "ambre", dice.Range(1, 2) } : Drop{ "os", dice.Range(2, 4) }; }
			void Strike(float strength, const vec3& from) override { m_Up = std::max(m_Up, 0.01f); m_Calm = 6.0f; Walker::Strike(strength, from); }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 bone(0.95f, 0.89f, 0.76f), flesh(0.66f, 0.34f, 0.30f);
				const float up = 0.20f * m_Up, claws = m_Ready > 0.0f ? 1.0f : 0.25f;
				out.push_back(Part(m_Tiles.Skin, { 0, 0.30f + up, -0.06f }, { 0.36f, 0.26f, 0.36f }, bone, { -0.08f, 0, 0 }));
				out.push_back(Part(m_Tiles.Skin, { 0, 0.20f + up, 0.36f }, { 0.22f, 0.14f, 0.16f }, bone * 0.92f, { 0.10f, 0, 0 }));
				for (const float side : { -1.0f, 1.0f })
				{
					out.push_back(Part(m_Tiles.Skin, { side * 0.17f, 0.34f + up, 0.29f }, { 0.085f, 0.085f, 0.03f }, vec3(0.10f, 0.07f, 0.09f)));
					if (m_Up <= 0.05f) continue;
					BodyPart eye = Part(m_Tiles.Lamp, { side * 0.17f, 0.34f + up, 0.325f }, vec3(0.035f + 0.02f * claws), glm::mix(vec3(1.0f, 0.74f, 0.30f), vec3(1.0f, 0.34f, 0.18f), claws));
					eye.Glow = m_Up;
					out.push_back(eye);
					for (int leg = 0; leg < 3; ++leg)
					{
						const float step = 0.07f * std::sin(Stride() * 7.0f + 2.1f * float(leg) + (side > 0.0f ? 3.14f : 0.0f));
						out.push_back(Part(m_Tiles.Skin, { side * 0.40f, 0.14f * m_Up, -0.26f + 0.20f * float(leg) + step }, { 0.035f, 0.17f * m_Up, 0.035f }, flesh, { 0, 0, side * 0.45f }));
					}
					out.push_back(Part(m_Tiles.Skin, { side * 0.40f, 0.26f + 0.22f * claws, 0.36f }, { 0.05f, 0.05f, 0.18f }, flesh, { -0.7f * claws, side * -0.25f, 0 }));
					out.push_back(Part(m_Tiles.Shell, { side * 0.38f, 0.30f + 0.42f * claws, 0.54f }, { 0.09f, 0.07f, 0.12f }, flesh * 1.3f, { -0.7f * claws, 0, 0 }));
				}
			}

		protected:
			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				const bool close = senses.Prey && std::abs(toward.y) < 5.0f;
				if (close && flat < (m_Calm > 0.0f ? 16.0f : 4.5f)) m_Calm = 6.0f;
				else m_Calm -= dt;
				m_Up = glm::clamp(m_Up + (m_Calm > 0.0f ? 3.0f : -2.0f) * dt, 0.0f, 1.0f);
				m_Rest -= dt;
				if (m_Calm <= 0.0f || m_Up < 1.0f || !close) { m_Ready = m_Run = 0.0f; Go(senses.Where, Yaw, 0.0f, dt); return; }
				if (m_Run > 0.0f)
				{
					m_Run -= dt;
					Go(senses.Where, m_Way, 7.6f, dt);
					if (flat < 1.25f && std::abs(toward.y) < 1.5f) { senses.Prey->Blow(m_Body.Position, 9.0f); if (senses.Heard) senses.Heard(Sound::Strike, m_Body.Position); m_Run = 0.0f; }
					if (m_Run <= 0.0f) m_Rest = 1.8f;
					return;
				}
				if (m_Ready > 0.0f)
				{
					if (m_Ready > 0.2f) m_Way = yaw;   // then it does not turn any more
					Go(senses.Where, m_Way, 0.0f, dt);
					if ((m_Ready -= dt) <= 0.0f) { m_Run = 0.9f; if (senses.Heard) senses.Heard(Sound::Throw, m_Body.Position); }
					return;
				}
				if (m_Rest <= 0.0f && flat < 7.0f) { m_Ready = 0.7f; m_Side = senses.Dice.Chance(0.5f) ? 1.0f : -1.0f; return; }
				if (flat > 6.0f) Go(senses.Where, yaw, 3.6f, dt);
				else Go(senses.Where, yaw + m_Side * (1.57f + 0.3f * (4.0f - flat)), 2.4f, dt);
			}

		private:
			Tiles m_Tiles;
			float m_Up = 0.0f, m_Calm = 0.0f, m_Rest = 0.6f, m_Ready = 0.0f, m_Run = 0.0f, m_Way = 0.0f, m_Side = 1.0f;   // m_Up: out of its skull, 0..1
		};

		// A long low one, with lumps of amber down its back that light its way. What it likes are Red Roots.
		class AmberNewt final : public Walker
		{
		public:
			explicit AmberNewt(const Tiles& tiles) : Walker(16.0f, 0.8f, 0.6f), m_Tiles(tiles) { m_Pace = 1.0f; m_Flight = 4.2f; }
			Drop Leaves(Random& dice) const override { return { "ambre", dice.Range(1, 2) }; }
			const char* Craves() const override { return "racine_rouge"; }
			const char* Sheds() const override { return "ambre"; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 skin(0.66f, 0.38f, 0.40f), belly(0.86f, 0.62f, 0.46f), amber(1.0f, 0.62f, 0.20f);
				const float step = Stride() * 5.0f;
				const auto sway = [&](float back) { return 0.07f * back * std::sin(step * 0.8f + m_Age * 0.9f - back * 1.5f); };
				out.push_back(Part(m_Tiles.Skin, { 0, 0.24f, 0 }, { 0.19f, 0.12f, 0.36f }, skin));
				out.push_back(Part(m_Tiles.Skin, { 0, 0.15f, 0.02f }, { 0.16f, 0.06f, 0.33f }, belly));
				out.push_back(Part(m_Tiles.Skin, { 0, 0.28f, 0.50f }, { 0.20f, 0.10f, 0.18f }, skin * 1.12f));
				for (int i = 0; i < 4; ++i) out.push_back(Part(m_Tiles.Skin, { sway(float(i + 1)), 0.23f - 0.02f * float(i), -0.44f - 0.19f * float(i) }, { 0.12f - 0.024f * float(i), 0.09f - 0.016f * float(i), 0.11f }, skin * (1.0f + 0.05f * float(i))));
				for (int i = 0; i < 4; ++i)
				{
					BodyPart lump = Part(m_Tiles.Shell, { i == 3 ? sway(1.0f) : 0.0f, 0.38f - 0.015f * float(i), 0.24f - 0.23f * float(i) }, vec3(0.085f - 0.010f * float(i)), amber, { 0.785f, 0, 0.5f });
					lump.Glow = 0.75f + 0.2f * std::sin(m_Age * 1.8f - 0.8f * float(i));
					out.push_back(lump);
				}
				for (const float side : { -1.0f, 1.0f })
				{
					out.push_back(Part(m_Tiles.Lamp, { side * 0.17f, 0.36f, 0.56f }, vec3(0.045f), { 0.12f, 0.08f, 0.10f }));
					for (const float front : { -1.0f, 1.0f })
						out.push_back(Part(m_Tiles.Skin, { side * 0.25f, 0.09f, front * 0.24f + 0.08f * std::sin(step + (side * front > 0.0f ? 0.0f : 3.14f)) }, { 0.08f, 0.09f, 0.05f }, skin * 0.85f, { 0, 0, side * 0.5f }));
				}
			}

		private:
			Tiles m_Tiles;
		};

		// Hangs from the ceiling like one more stone, and lets itself fall on who goes by.
		class Dripfang final : public Creature
		{
		public:
			explicit Dripfang(const Tiles& tiles) : Creature(27.0f, 0.7f, 0.9f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.6f) ? Drop{ "eclat_ferrane", dice.Range(1, 2) } : Drop{ "eclat_creux", 1 }; }
			void Strike(float strength, const vec3& from) override { Creature::Strike(strength, from); if (m_State == State::Hangs) Fall(); }

			void Build(std::vector<BodyPart>& out) const override
			{
				const vec3 stone(0.44f, 0.40f, 0.58f);
				const float open = m_State == State::Hangs ? m_Warned * 1.5f : 0.5f + 0.4f * std::sin(m_Age * 10.0f);
				// The point down; turned over once it stands.
				for (int i = 0; i < 4; ++i)
				{
					const float up = m_State == State::Hangs ? 0.78f - 0.2f * float(i) : 0.16f + 0.2f * float(i), half = 0.32f - 0.07f * float(i);
					out.push_back(Part(m_Tiles.Slab, { 0, up, 0 }, { half, 0.11f, half }, stone * (1.0f - 0.08f * float(i)), { 0, 0.5f * float(i), 0 }));
				}
				for (const float side : { -1.0f, 1.0f })
				{
					BodyPart eye = Part(m_Tiles.Lamp, { side * 0.13f, 0.52f, 0.27f }, vec3(0.045f, 0.02f + 0.03f * std::min(open, 1.0f), 0.03f), { 1.0f, 0.46f, 0.32f });
					eye.Glow = 0.9f;
					if (open > 0.05f) out.push_back(eye);
				}
			}

		protected:
			enum class State { Hangs, Falls, Hops };
			float Gravity() const override { return m_State == State::Hangs ? -14.0f : 24.0f; }   // it falls up

			void Think(Senses& senses, float dt) override
			{
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z));
				vec3& velocity = m_Body.Velocity;
				m_Bite -= dt;
				if (m_State == State::Hangs)
				{
					velocity.x = velocity.z = 0.0f;
					velocity.y = std::min(velocity.y, 6.0f);
					const bool near = senses.Prey && toward.y < 0.0f && toward.y > -16.0f && flat < 2.2f;
					m_Warned = std::max(0.0f, m_Warned + (near ? dt : -dt));
					m_Climb = velocity.y > 1.0f ? m_Climb + dt : 0.0f;
					if (m_Warned > 0.45f || m_Climb > 2.5f) Fall();   // or nothing to hang from
					return;
				}
				if (m_State == State::Falls && m_Body.OnGround()) { m_State = State::Hops; m_Until = 9.0f; if (senses.Heard) senses.Heard(Sound::Slam, m_Body.Position); }
				if (senses.Prey && m_Bite <= 0.0f && flat < 1.1f && std::abs(toward.y) < 1.9f) { senses.Prey->Blow(m_Body.Position, m_State == State::Falls ? 14.0f : 7.0f); m_Bite = 1.0f; }
				if (m_State != State::Hops) return;
				if ((m_Until -= dt) <= 0.0f || flat > 16.0f) { m_State = State::Hangs; m_Warned = 0.0f; return; }   // back up
				TurnTo(std::atan2(toward.x, toward.z), 6.0f, dt);
				if (!m_Body.OnGround()) return;
				velocity.x = velocity.z = 0.0f;
				if ((m_Hop -= dt) > 0.0f) return;
				m_Hop = 0.55f;
				velocity = vec3(std::sin(Yaw) * 4.6f, 6.6f, std::cos(Yaw) * 4.6f);
			}

		private:
			void Fall() { m_State = State::Falls; m_Warned = m_Climb = 0.0f; m_Body.Velocity = vec3(0.0f, -4.0f, 0.0f); }

			Tiles m_Tiles;
			State m_State = State::Hangs;
			float m_Warned = 0.0f, m_Until = 0.0f, m_Hop = 0.0f, m_Bite = 0.0f, m_Climb = 0.0f;
		};
	}

	void AddHollowKinds(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("ecaille"), set.Index("dalle"), set.Index("lueur") };
		const auto lit = [](const Place& p) { return p.Sky < 0.05f && p.Lamp > 0.25f; };
		kinds.push_back({ "aile_creux", "Gloamwing", 5, 0.5f, 0.5f, lit, [tiles] { return std::make_unique<Gloamwing>(tiles); } });
		kinds.push_back({ "dos_gemme", "Gemback", 3, 0.95f, 0.8f, lit, [tiles] { return std::make_unique<Gemback>(tiles); }, 0, "", 0.6f });
		kinds.back().Dwells = "mousse_creux";
		kinds.push_back({ "croc_goutte", "Dripfang", 3, 0.7f, 0.9f, [](const Place& p) { return p.Sky < 0.05f; }, [tiles] { return std::make_unique<Dripfang>(tiles); }, 0, "", 0.5f });
		kinds.back().Hostile = true;
		const auto bones = [](const Place& p) { return p.Sky < 0.05f && p.Ground == "sable_os"; };
		kinds.push_back({ "ambrin", "Amber Newt", 3, 0.8f, 0.6f, bones, [tiles] { return std::make_unique<AmberNewt>(tiles); } });
		kinds.back().Dwells = "sable_os";
		kinds.push_back({ "ronge_os", "Bonepicker", 3, 0.9f, 0.8f, bones, [tiles] { return std::make_unique<Bonepicker>(tiles); } });
		kinds.back().Hostile = true;
		kinds.back().Dwells = "sable_os";
	}
}
