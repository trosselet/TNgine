#include "Tool.h"

#include <cmath>
#include <functional>

#include <Game/Player/Vitals.h>

namespace Strates
{
	namespace
	{
		using glm::vec2, glm::vec3;

		// Along (0..1) and beside a segment; along < 0 outside.
		vec2 OnSegment(vec2 p, vec2 a, vec2 b)
		{
			const vec2 d = b - a;
			const float along = glm::dot(p - a, d) / glm::dot(d, d);
			if (along < 0.0f || along > 1.0f) return vec2(-1.0f);
			return vec2(along, glm::dot(p - a, glm::normalize(vec2(-d.y, d.x))));
		}

		const vec3 kNothing(-1.0f), kShaft(0.66f, 0.47f, 0.42f);
	}

	std::vector<Pixel> DrawPicture(int size, const std::function<glm::vec3(glm::vec2)>& color)
	{
		std::vector<Pixel> out(std::size_t(size) * size, Pixel{ 0, 0, 0, 0 });
		const float edge = 2.6f / float(size);
		for (int y = 0; y < size; ++y)
			for (int x = 0; x < size; ++x)
			{
				const glm::vec2 p = (glm::vec2(float(x), float(y)) + 0.5f) / float(size) * 2.0f - 1.0f;
				glm::vec3 c = color(p);
				if (c.x < 0.0f)
				{
					bool near = false;
					for (const glm::vec2 step : { glm::vec2(edge, 0), glm::vec2(-edge, 0), glm::vec2(0, edge), glm::vec2(0, -edge) }) near |= color(p + step).x >= 0.0f;
					if (!near) continue;
					c = glm::vec3(0.13f, 0.09f, 0.17f);
				}
				c = glm::clamp(c, 0.0f, 1.0f) * 255.0f + 0.5f;
				out[std::size_t(y) * size + x] = { std::uint8_t(c.r), std::uint8_t(c.g), std::uint8_t(c.b), 255 };
			}
		return out;
	}

	std::vector<Pixel> Tool::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			if (OnHead(p)) return m_Grade.Color * (0.72f + 0.38f * std::floor(glm::fract((p.x + p.y) * 1.7f) * 3.0f) / 2.0f);   // facets
			const vec2 shaft = OnSegment(p, { -0.78f, 0.80f }, { 0.22f, -0.20f });
			if (shaft.x >= 0.0f && std::abs(shaft.y) < 0.10f) return kShaft * (shaft.y > 0.0f ? 0.75f : 1.1f);
			return kNothing;
		});
	}

	std::vector<Pixel> Blade::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			const vec2 grip = OnSegment(p, { -0.84f, 0.84f }, { -0.46f, 0.46f });
			if (grip.x >= 0.0f && std::abs(grip.y) < 0.10f) return kShaft * (grip.y > 0.0f ? 0.75f : 1.1f);
			const vec2 guard = OnSegment(p, { -0.68f, 0.18f }, { -0.18f, 0.68f });
			if (guard.x >= 0.0f && std::abs(guard.y) < 0.09f) return m_Color * 0.62f;
			// Wider past the middle, one side cut straight.
			const vec2 at = OnSegment(p, { -0.42f, 0.42f }, { 0.88f, -0.88f });
			const float half = at.x < 0.72f ? 0.12f + 0.10f * at.x : 0.19f * (1.0f - at.x) / 0.28f;
			if (at.x >= 0.0f && at.y > -half && at.y < half * 0.8f) return m_Color * (at.y > 0.0f ? 0.78f : 1.08f);
			return kNothing;
		});
	}

	bool Burin::OnHead(vec2 p) const
	{
		// Two points, bent back over the handle.
		const vec2 from = p - vec2(-0.42f, 0.42f);
		const float far = glm::length(from), aside = std::abs(std::atan2(from.x + from.y, from.x - from.y));
		return aside < 0.80f && std::abs(far - 1.10f + 0.10f * aside) < 0.17f * (1.0f - aside / 0.86f) + 0.03f;
	}

	bool Hammer::OnHead(vec2 p) const
	{
		const vec2 along = glm::normalize(vec2(1.0f, -1.0f)), at = p - vec2(0.42f, -0.42f);
		return std::abs(glm::dot(at, along)) < 0.26f && std::abs(at.x * along.y - at.y * along.x) < 0.52f;
	}

	bool Serpe::OnHead(vec2 p) const
	{
		return glm::length(p - vec2(0.16f, -0.32f)) < 0.62f && glm::length(p - vec2(0.02f, -0.06f)) > 0.56f && p.x > -0.42f;
	}

	bool Racloir::OnHead(vec2 p) const
	{
		const vec2 at = OnSegment(p, { 0.08f, -0.06f }, { 0.62f, -0.60f });
		if (at.x < 0.0f || std::abs(at.y) > 0.52f) return false;
		return at.x < 0.55f || glm::fract(at.y * 4.8f + 0.25f) < 0.55f;   // the teeth
	}

	bool Food::Use(UseContext& context) const
	{
		constexpr float kEnough = Vitals::kFull - 2.0f;
		if (!context.Who) return false;
		if (context.Who->Warmth() > kEnough && context.Who->Vigour() > kEnough && (m_Breath <= 0.0f || context.Who->Breath() > kEnough)) return false;   // not wasted
		context.Who->Feed(m_Warmth, m_Vigour);
		context.Who->Breathe(m_Breath);
		return true;
	}

	std::vector<Pixel> Material::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			switch (m_Shape)
			{
			case Shape::Rod:
			{
				const vec2 at = OnSegment(p, { -0.72f, 0.74f }, { 0.72f, -0.70f });
				if (at.x < 0.0f || std::abs(at.y) > 0.13f) return kNothing;
				return m_Color * (glm::fract(at.x * 4.0f) < 0.12f ? 0.6f : at.y > 0.0f ? 0.8f : 1.1f);
			}
			case Shape::Plate:
			{
				// Three thin beds, one over the other.
				for (int bed = 0; bed < 3; ++bed)
				{
					const vec2 q = p - vec2(0.08f * float(bed - 1), 0.34f - 0.34f * float(bed));
					if (std::abs(q.x) + std::abs(q.y) * 2.2f < 0.78f) return m_Color * (0.72f + 0.16f * float(2 - bed) + (q.y < -0.02f ? 0.12f : 0.0f));
				}
				return kNothing;
			}
			case Shape::Drop:
			{
				const float r = glm::length((p - vec2(0.0f, 0.18f)) / vec2(0.56f, p.y < 0.18f ? 0.95f - 0.5f * std::abs(p.x) : 0.56f));
				if (r > 1.0f) return kNothing;
				return glm::length(p - vec2(-0.2f, 0.12f)) < 0.14f ? vec3(1.0f, 0.97f, 0.88f) : m_Color * (1.15f - 0.4f * r);
			}
			default:
				for (const glm::vec4 shard : { glm::vec4(-0.30f, 0.30f, 0.30f, 0.50f), glm::vec4(0.34f, 0.34f, 0.26f, 0.38f), glm::vec4(0.06f, -0.24f, 0.32f, 0.62f) })
				{
					const vec2 q = (p - vec2(shard.x, shard.y)) / vec2(shard.z, shard.w);
					if (std::abs(q.x) + std::abs(q.y) < 1.0f) return m_Color * (q.x < -0.15f ? 1.2f : q.x < 0.3f ? 0.95f : 0.7f);
				}
				return kNothing;
			}
		});
	}
}
