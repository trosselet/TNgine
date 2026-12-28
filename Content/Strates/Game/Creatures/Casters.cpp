#include "Bestiary.h"

#include <algorithm>
#include <cmath>

#include <glm/gtc/matrix_transform.hpp>

#include <Game/Player/BlockRay.h>
#include <Game/World/World.h>

namespace Strates
{
	// Those that strike from afar. What they throw can be struck back at them.
	namespace
	{
		using glm::vec3;

		struct Tiles { std::uint16_t Skin, Slab, Lamp; };

		// Keeps its distance, gathers itself, then throws. Derive from it to give one its look and its shot.
		class Caster : public Walker
		{
		public:
			using Walker::Walker;

		protected:
			struct Manner { float Nearest, Farthest, Every, Speed; };   // blocks, seconds, blocks a second along the ground
			virtual Manner Ways() const = 0;
			virtual Shot Throws() const = 0;
			virtual vec3 Hand() const { return m_Body.Position + vec3(0.0f, m_Body.Height, 0.0f); }
			float Gathering() const { return m_Gathering / kGather; }   // 0..1, then it throws

			void Think(Senses& senses, float dt) override
			{
				const std::uint8_t light = senses.Where.GetLight(BlockAt(m_Body.Position + vec3(0.0f, 0.6f, 0.0f)));
				if (senses.Night < 0.25f && (light >> 4) > 8) m_Vigour -= dt * 2.0f;   // the morning
				const vec3 toward = senses.Player - m_Body.Position;
				const float flat = glm::length(glm::vec2(toward.x, toward.z)), yaw = std::atan2(toward.x, toward.z);
				const Manner ways = Ways();
				if (!senses.Prey || m_Friend || flat > ways.Farthest + 8.0f) { m_Gathering = 0.0f; Walker::Think(senses, dt); return; }
				if (m_Gathering > 0.0f)
				{
					Go(senses.Where, yaw, 0.0f, dt);
					if ((m_Gathering += dt) < kGather) return;
					m_Gathering = 0.0f;
					m_Until = ways.Every * (0.8f + 0.4f * senses.Dice.Unit());
					Throw(senses, ways.Speed);
					return;
				}
				m_Until -= dt;
				if (flat < ways.Nearest) Go(senses.Where, yaw + 3.14159f, 3.1f, dt);
				else Go(senses.Where, yaw, flat > ways.Farthest ? 2.6f : 0.0f, dt);
				if (m_Until <= 0.0f && flat < ways.Farthest && Sees(senses)) m_Gathering = 0.001f;
			}

		private:
			bool Sees(const Senses& senses) const
			{
				const vec3 gap = senses.Player + vec3(0.0f, 1.2f, 0.0f) - Hand();
				const float far = glm::length(gap);
				const BlockHit wall = CastBlockRay(senses.Where, Hand(), gap / std::max(far, 0.01f), far);
				return !wall.Hit || !senses.Where.TraitsAt(wall.Block).Solid;
			}

			// At where one stands now: whoever keeps moving is missed.
			void Throw(Senses& senses, float speed)
			{
				if (!senses.Shoots) return;
				const Shot shot = Throws();
				const vec3 gap = senses.Player + vec3(0.0f, 0.9f, 0.0f) - Hand();
				const float flat = std::max(0.5f, glm::length(glm::vec2(gap.x, gap.z))), time = flat / speed;
				senses.Shoots(Hand(), { gap.x / time, gap.y / time + 0.5f * shot.Weight * time, gap.z / time }, shot);
				if (senses.Heard) senses.Heard(Sound::Throw, Hand());
			}

			static constexpr float kGather = 0.7f;
			float m_Gathering = 0.0f, m_Until = 1.0f;
		};

		// Dark places. A cairn of flints that grinds one of its own against another, and lets fly.
		class Flintspitter final : public Caster
		{
		public:
			explicit Flintspitter(const Tiles& tiles) : Caster(16.0f, 0.8f, 1.5f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return dice.Chance(0.4f) ? Drop{ "fleche", dice.Range(2, 4) } : Drop{ "eclat_ferrane", dice.Range(1, 3) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float grind = Gathering(), step = std::sin(Stride() * 5.0f) * 0.12f;
				const vec3 flint(0.44f, 0.46f, 0.56f);
				for (int side = -1; side <= 1; side += 2) out.push_back(Part(m_Tiles.Slab, { 0.22f * float(side), 0.18f, step * float(side) }, { 0.09f, 0.18f, 0.13f }, flint * 0.8f));
				for (int i = 0; i < 3; ++i) out.push_back(Part(m_Tiles.Slab, { 0, 0.48f + 0.26f * float(i), 0 }, { 0.36f - 0.07f * float(i), 0.12f, 0.30f - 0.05f * float(i) }, flint * (1.0f + 0.12f * float(i)), { 0, 0.5f * float(i) + grind * 6.0f * float(i % 2 ? 1 : -1), 0 }));
				BodyPart eye = Part(m_Tiles.Lamp, { 0, 0.88f, 0.26f }, { 0.15f, 0.03f + 0.04f * grind, 0.03f }, glm::mix(vec3(0.62f, 0.86f, 1.0f), vec3(1.0f, 0.86f, 0.5f), grind));
				eye.Glow = 1.0f;
				out.push_back(eye);
				for (int i = 0; i < 4; ++i)   // its next ones, turning over its head
				{
					const float around = float(i) * 1.5708f + m_Age * (1.0f + 7.0f * grind), far = 0.34f * (1.0f - 0.7f * grind);
					out.push_back(Part(m_Tiles.Slab, { std::sin(around) * far, 1.36f + 0.05f * std::sin(m_Age * 3.0f + float(i)), std::cos(around) * far }, { 0.06f, 0.10f, 0.05f }, flint * 1.5f, { 0.6f, around, 0 }));
				}
			}

		protected:
			Manner Ways() const override { return { 6.0f, 15.0f, 1.9f, 17.0f }; }
			Shot Throws() const override { return { .Harm = 9.0f, .Color = { 0.66f, 0.78f, 1.0f }, .As = Shot::Look::Orb, .Weight = 6.0f }; }

		private:
			Tiles m_Tiles;
		};

		// Cinder Barrens by night. A pot of embers on three legs, that lobs what boils in it.
		class Cinderjack final : public Caster
		{
		public:
			explicit Cinderjack(const Tiles& tiles) : Caster(22.0f, 1.0f, 1.3f), m_Tiles(tiles) {}
			bool Fireproof() const override { return true; }
			Drop Leaves(Random& dice) const override { return dice.Chance(0.35f) ? Drop{ "ecaille_braise", 1 } : Drop{ "eclat_braisite", dice.Range(2, 4) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float boil = Gathering(), squat = 0.12f * boil;
				const vec3 iron(0.34f, 0.26f, 0.32f), ember(1.0f, 0.46f + 0.3f * boil, 0.16f);
				for (int i = 0; i < 3; ++i)
				{
					const float around = float(i) * 2.0944f;
					out.push_back(Part(m_Tiles.Skin, { std::sin(around) * 0.34f, 0.22f, std::cos(around) * 0.34f }, { 0.07f, 0.24f, 0.07f }, iron * 0.8f, { 0.25f * std::sin(Stride() * 5.0f + around), around, 0 }));
				}
				for (int i = 0; i < 2; ++i) out.push_back(Part(m_Tiles.Slab, { 0, 0.60f - squat, 0 }, { 0.46f, 0.26f, 0.32f }, iron * (1.0f + 0.2f * float(i)), { 0, 0.785f * float(i) + 0.4f, 0 }));
				out.push_back(Part(m_Tiles.Slab, { 0, 0.92f - squat, 0 }, { 0.50f, 0.06f, 0.50f }, iron * 1.4f));
				BodyPart brew = Part(m_Tiles.Lamp, { 0, 0.99f - squat, 0 }, { 0.36f, 0.05f, 0.36f }, ember);
				brew.Glow = 1.0f;
				out.push_back(brew);
				for (int side = -1; side <= 1; side += 2)
				{
					BodyPart eye = Part(m_Tiles.Lamp, { 0.16f * float(side), 0.62f - squat, 0.44f }, { 0.06f, 0.05f, 0.03f }, ember);
					eye.Glow = 1.0f;
					out.push_back(eye);
				}
				for (int i = 0; i < 5; ++i)   // sparks, higher as it boils
				{
					const float rise = glm::fract(m_Age * (0.7f + boil) + float(i) * 0.2f);
					BodyPart spark = Part(m_Tiles.Lamp, { 0.22f * std::sin(float(i) * 2.4f), 1.05f - squat + rise * (0.35f + 0.6f * boil), 0.22f * std::cos(float(i) * 2.4f) }, vec3(0.045f * (1.0f - rise) + 0.01f), ember, { m_Age, float(i), 0 });
					spark.Glow = 1.0f;
					out.push_back(spark);
				}
			}

		protected:
			Manner Ways() const override { return { 5.0f, 17.0f, 3.0f, 9.0f }; }
			Shot Throws() const override { return { .Harm = 17.0f, .Color = { 1.0f, 0.46f, 0.16f }, .As = Shot::Look::Orb, .Weight = 13.0f, .Burst = 2.4f }; }

		private:
			Tiles m_Tiles;
		};

		// Shiver Fields by night. Splinters of ice around a cold light, drifting over the snow.
		class Rimewisp final : public Caster
		{
		public:
			explicit Rimewisp(const Tiles& tiles) : Caster(12.0f, 0.7f, 0.9f), m_Tiles(tiles) {}
			Drop Leaves(Random& dice) const override { return { "eclat_luminelle", dice.Range(1, 2) }; }

			void Build(std::vector<BodyPart>& out) const override
			{
				const float hush = Gathering();
				const vec3 ice(0.72f, 0.90f, 1.05f);
				BodyPart heart = Part(m_Tiles.Lamp, { 0, 0.45f, 0 }, vec3(0.13f + 0.09f * hush), { 0.62f, 0.92f, 1.0f }, { m_Age, m_Age * 0.7f, 0 });
				heart.Glow = 1.0f;
				out.push_back(heart);
				for (int i = 0; i < 7; ++i)
				{
					const float around = float(i) * 0.8976f + m_Age * 0.8f, far = 0.42f - 0.20f * hush, up = 0.45f + 0.22f * std::sin(m_Age * 1.7f + float(i) * 1.9f);
					BodyPart splinter = Part(m_Tiles.Slab, { std::sin(around) * far, up, std::cos(around) * far }, { 0.045f, 0.24f, 0.07f }, ice, { 0.35f, around, 0 });
					splinter.Glow = 0.35f;
					out.push_back(splinter);
				}
			}

		protected:
			Manner Ways() const override { return { 5.0f, 13.0f, 2.4f, 12.0f }; }
			Shot Throws() const override { return { .Harm = 5.0f, .Color = { 0.62f, 0.92f, 1.0f }, .As = Shot::Look::Orb, .Weight = 1.0f, .Chill = 4.0f }; }
			vec3 Hand() const override { return m_Body.Position + vec3(0.0f, 0.45f, 0.0f); }
			float Gravity() const override { return 0.0f; }

			void Think(Senses& senses, float dt) override
			{
				Caster::Think(senses, dt);
				// Two blocks over whatever is below.
				const glm::ivec3 here = BlockAt(m_Body.Position);
				int drop = 0;
				while (drop < 6 && !senses.Where.TraitsAt(here - glm::ivec3(0, drop + 1, 0)).Solid && !senses.Where.TraitsAt(here - glm::ivec3(0, drop + 1, 0)).Fluid) ++drop;
				const float height = m_Body.Position.y - float(here.y - drop);
				m_Body.Velocity.y += ((2.0f + 0.3f * std::sin(m_Age * 2.0f) - height) * 1.6f - m_Body.Velocity.y) * std::min(1.0f, 4.0f * dt);
			}

		private:
			Tiles m_Tiles;
		};
	}

	void AddCasters(std::vector<CreatureKind>& kinds, TileSet& set)
	{
		const Tiles tiles{ set.Index("peau"), set.Index("dalle"), set.Index("lueur") };
		const auto add = [&](const char* key, const char* name, int most, float width, float height, auto likes, auto make, float chance)
		{
			CreatureKind kind{ key, name, most, width, height, likes, make, 0, "", chance };
			kind.Hostile = true;
			kinds.push_back(std::move(kind));
		};
		// Out in the open on a Restless Night; else each in its own place.
		const auto out = [](const Place& p) { return p.Restless && p.Sky > 0.5f && p.Night > 0.7f && p.Lamp < 0.4f; };
		const auto night = [](const Place& p, const char* country) { return p.Country == country && p.Sky > 0.5f && p.Night > 0.7f && p.Lamp < 0.4f; };
		add("crachesilex", "Flintspitter", 2, 0.8f, 1.5f, [=](const Place& p) { return out(p) || (p.Sky < 0.1f && p.Lamp < 0.2f); }, [tiles] { return std::make_unique<Flintspitter>(tiles); }, 0.4f);
		add("marmitard", "Cinderjack", 2, 1.0f, 1.3f, [=](const Place& p) { return out(p) || night(p, "Cinder Barrens"); }, [tiles] { return std::make_unique<Cinderjack>(tiles); }, 0.7f);
		add("feu_de_givre", "Rimewisp", 3, 0.7f, 0.9f, [=](const Place& p) { return out(p) || night(p, "Shiver Fields"); }, [tiles] { return std::make_unique<Rimewisp>(tiles); }, 0.7f);
	}
}
