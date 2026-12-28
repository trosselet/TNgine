#include "Weather.h"

#include <algorithm>
#include <cmath>

#include <Game/World/World.h>

namespace Strates
{
	namespace
	{
		struct Look
		{
			const char* Name;
			glm::vec3 Half, Speed, Color, Haze;
			float Warmth, Dimmed, Closer, Glow;
			int Count;
		};

		const Look kLooks[] = {
			{ "Rain", { 0.007f, 0.20f, 0.007f }, { 0.8f, -15.0f, 0.4f }, { 0.55f, 0.72f, 0.86f }, { 0.44f, 0.52f, 0.60f }, -0.20f, 0.65f, 0.15f, 0.0f, 300 },
			{ "Dustfall", { 0.030f, 0.012f, 0.030f }, { 5.5f, -1.4f, 2.0f }, { 0.96f, 0.62f, 0.48f }, { 0.86f, 0.58f, 0.44f }, 0.0f, 0.45f, 0.55f, 0.0f, 260 },
			{ "Rimefall", { 0.026f, 0.026f, 0.026f }, { 0.7f, -2.2f, 0.5f }, { 0.90f, 0.95f, 1.0f }, { 0.72f, 0.78f, 0.88f }, -0.28f, 0.45f, 0.35f, 0.0f, 300 },
			{ "Sporefall", { 0.022f, 0.022f, 0.022f }, { 0.3f, -0.7f, 0.2f }, { 0.70f, 0.95f, 0.80f }, { 0.46f, 0.46f, 0.66f }, 0.22f, 0.35f, 0.20f, 0.8f, 200 },
			{ "Clear", {}, {}, {}, {}, 0.0f, 0.0f, 0.0f, 0.0f, 0 },   // under a roof of rock
		};
		const Look& LookOf(Fall fall) { return kLooks[std::size_t(fall)]; }
	}

	Weather::Weather(TileSet& tiles, std::uint32_t seed) : m_Noise(seed ^ 0x5EA50Bu), m_Tile(tiles.Index("lueur")) {}

	void Weather::Update(float date, Fall country, bool forced, float dt)
	{
		float wanted = forced ? 1.0f : glm::smoothstep(0.10f, 0.28f, m_Noise.At(date * 3.0f, 7.5f));
		if (country == Fall::None) wanted = 0.0f;
		if (country != m_Kind)   // the old one stops before the new one starts
		{
			if (m_Strength <= 0.0f) m_Kind = country;
			wanted = 0.0f;
		}
		m_Strength += std::clamp(wanted - m_Strength, -dt * 0.25f, dt * 0.12f);
	}

	const char* Weather::Name() const { return m_Strength > 0.15f ? LookOf(m_Kind).Name : "Clear"; }
	float Weather::WarmthRate() const { return LookOf(m_Kind).Warmth * m_Strength; }

	void Weather::Apply(const World& world, FrameView& view) const
	{
		if (m_Strength <= 0.0f) return;
		const Look& look = LookOf(m_Kind);
		view.SunLight *= 1.0f - look.Dimmed * m_Strength;
		view.SkyLight *= 1.0f - 0.25f * m_Strength;
		const glm::vec3 haze = look.Haze * (1.0f - 0.95f * view.Night);
		view.Horizon = glm::mix(view.Horizon, haze, 0.75f * m_Strength);
		view.Zenith = glm::mix(view.Zenith, haze * 0.7f, 0.65f * m_Strength);
		view.ViewDistance *= 1.0f - look.Closer * m_Strength;
		if (view.Underwater) return;

		// A box of falling things that follows the eye: each comes back on the other side.
		const glm::vec3 size(18.0f, 14.0f, 18.0f);
		const int count = int(float(look.Count) * m_Strength);
		for (int i = 0; i < count; ++i)
		{
			Random dice(std::uint64_t(i) * 7919u + 13u);
			glm::vec3 at(dice.Unit(), dice.Unit(), dice.Unit());
			const float haste = 0.8f + 0.4f * dice.Unit();
			at = at * size + look.Speed * haste * std::fmod(view.Time, 2048.0f) - view.Eye;
			at = view.Eye + at - size * glm::floor(at / size) - size * 0.5f;
			if (glm::length(glm::vec2(at.x - view.Eye.x, at.z - view.Eye.z)) < 1.2f) continue;   // against the eye, a drop would be a wall
			// Whatever stands anywhere above stops it, and it ends where it lands.
			const float roof = world.RoofOver(BlockAt(at).x, BlockAt(at).z), top = at.y + look.Half.y, foot = std::max(at.y - look.Half.y, roof);
			if (foot >= top) continue;
			const int light = world.GetLight(BlockAt(at));
			BodyPart part;
			part.Center = { at.x, (top + foot) * 0.5f, at.z };
			part.Half = { look.Half.x, (top - foot) * 0.5f, look.Half.z };
			part.Color = look.Color;
			part.Tile = m_Tile;
			part.Glow = std::max(look.Glow, 0.6f * (1.0f - view.Night));   // the sky lights it from all sides
			part.Lamp = float(light & 15) / float(kMaxLight);
			view.Bodies.push_back(part);
		}
	}
}
