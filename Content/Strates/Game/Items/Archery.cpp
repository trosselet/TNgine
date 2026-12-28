#include "Archery.h"

#include <cmath>

#include <Game/Player/Vitals.h>

#include "Inventory.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

	namespace
	{
		const vec3 kNothing(-1.0f), kWood(0.80f, 0.60f, 0.50f);

		// Along the rising diagonal of a picture (x: 0 at its foot .. 1 at its head), and across it.
		vec2 Slant(vec2 p) { return { ((p.x - p.y) * 0.7071f + 1.0f) * 0.5f, (p.x + p.y) * 0.7071f }; }
	}

	std::vector<Pixel> Arrow::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 at = Slant(p);
			if (at.x > 0.74f && at.x < 1.04f && std::abs(at.y) < (1.04f - at.x) * 0.85f) return m_Shot.Color * (at.y > 0.0f ? 0.8f : 1.15f);
			if (at.x > -0.04f && at.x < 0.26f && std::abs(at.y) < 0.24f && std::abs(at.y) > 0.05f) return vec3(0.96f, 0.90f, 0.80f) * (at.y > 0.0f ? 0.8f : 1.0f);
			if (at.x > 0.0f && at.x < 0.80f && std::abs(at.y) < 0.075f) return kWood;
			return kNothing;
		});
	}

	bool Bow::Use(UseContext& context) const
	{
		if (!context.Bag || context.Drawn < kLeast) return false;
		for (int slot = 0; slot < Inventory::kSlots; ++slot)
		{
			const auto* arrow = context.Bag->At(slot).Empty() ? nullptr : dynamic_cast<const Arrow*>(context.Bag->At(slot).What);
			if (!arrow) continue;
			context.Thrown = arrow->What();
			context.Thrown.Harm *= m_Force * context.Bag->Held().Power() * (0.3f + 0.7f * context.Drawn);
			context.Thrown.Speed = 14.0f + 28.0f * context.Drawn;
			context.Pause = 0.12f;
			context.Bag->TakeOne(slot);
			context.Bag->WearOut(context.Bag->Selected());
			return false;   // the bow stays
		}
		context.Told = "No arrows left";
		return false;
	}

	std::vector<Pixel> Bow::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 at = Slant(p);
			const float along = at.x * 2.0f - 1.0f, limb = -0.52f + 0.86f * along * along;   // two limbs that curl back at the tips
			const float curl = std::abs(along) > 0.82f ? 0.16f : 0.0f;
			if (std::abs(along) < 0.98f && std::abs(at.y - limb + curl) < 0.10f) return std::abs(along) < 0.16f ? kWood * 0.7f : m_Color * (1.1f - 0.3f * std::abs(along));
			if (std::abs(along) < 0.86f && std::abs(at.y - 0.14f) < 0.04f) return vec3(0.97f, 0.92f, 0.84f);
			return kNothing;
		});
	}

	bool Staff::Use(UseContext& context) const
	{
		if (!context.Bag || !context.Who) return false;
		if (!context.Who->Spend(m_Warmth)) { context.Told = "Too cold for that"; context.Pause = 0.5f; return false; }
		context.Thrown = m_Shot;
		context.Thrown.Harm *= context.Bag->Held().Power();
		context.Pause = m_Pause;
		context.Bag->WearOut(context.Bag->Selected());
		return false;
	}

	std::vector<Pixel> Staff::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 at = Slant(p);
			const float orb = glm::length(p - vec2(0.50f, -0.50f));
			if (orb < 0.25f) return m_Shot.Color * (1.25f - 1.6f * orb);
			if (orb < 0.42f && orb > 0.32f && p.x - p.y < 1.25f) return kWood * 0.8f;   // the claw that holds it
			if (at.x > 0.0f && at.x < 0.68f && std::abs(at.y) < 0.09f) return kWood * (glm::fract(at.x * 5.0f) < 0.15f ? 0.65f : 1.0f);
			return kNothing;
		});
	}

	bool Flask::Use(UseContext& context) const
	{
		context.Thrown = m_Shot;
		return true;
	}

	std::vector<Pixel> Flask::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			if (std::abs(p.x) < 0.15f && p.y > -0.86f && p.y < -0.62f) return kWood;
			if (std::abs(p.x) < 0.20f && p.y >= -0.62f && p.y < -0.20f) return vec3(0.80f, 0.90f, 0.96f);
			const float r = glm::length((p - vec2(0.0f, 0.26f)) / vec2(0.62f, 0.56f));
			if (r > 1.0f) return kNothing;
			if (p.y < 0.08f || r > 0.88f) return vec3(0.80f, 0.90f, 0.96f);
			return glm::fract(p.x * 2.3f + p.y * 3.1f) < 0.22f ? vec3(1.0f, 0.92f, 0.70f) : m_Shot.Color;
		});
	}
}
