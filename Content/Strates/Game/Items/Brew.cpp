#include "Brew.h"

#include <algorithm>
#include <cmath>
#include <sstream>

#include <Game/Player/Vitals.h>

namespace Strates
{
	using glm::vec2, glm::vec3;

	bool Brew::Use(UseContext& context) const
	{
		if (!context.Drunk) return false;
		context.Drunk->Drink(*this, m_Seconds);
		context.Told = Name() + ": " + m_Told;
		context.Pause = 0.6f;
		return true;
	}

	std::vector<Pixel> Brew::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A tall flask in three swellings, one bed of colour in each.
			if (std::abs(p.x) < 0.17f && p.y > -0.96f && p.y < -0.74f) return vec3(0.80f, 0.60f, 0.50f);
			for (int i = 0; i < 3; ++i)
			{
				const vec2 q = (p - vec2(0.0f, -0.46f + 0.50f * float(i))) / vec2(0.30f + 0.13f * float(i), 0.33f);
				if (glm::length(q) > 1.0f) continue;
				if (q.x < -0.35f && q.x > -0.62f && std::abs(q.y) < 0.45f) return vec3(0.96f, 0.98f, 1.0f);
				return i == 0 ? vec3(0.74f, 0.82f, 0.90f) : m_Color * (1.12f - 0.22f * float(i) - 0.2f * q.x);
			}
			return vec3(-1.0f);
		});
	}

	bool Meal::Use(UseContext& context) const
	{
		if (!context.Who || !Brew::Use(context)) return false;
		context.Who->Feed(m_Warmth, m_Vigour);
		return true;
	}

	std::vector<Pixel> Meal::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A deep bowl, full to the rim, and its steam.
			if (p.y < -0.30f) return std::abs(p.x - 0.12f * std::sin(p.y * 9.0f) - (p.x > 0.0f ? 0.28f : -0.28f)) < 0.07f && p.y > -0.86f ? vec3(0.92f, 0.92f, 0.96f) : vec3(-1.0f);
			if (const vec2 top = (p - vec2(0.0f, -0.06f)) / vec2(0.80f, 0.22f); glm::length(top) < 1.0f)
				return glm::length(top) > 0.84f ? vec3(0.86f, 0.70f, 0.56f) : std::sin(p.x * 17.0f) * std::sin(p.y * 31.0f) > 0.45f ? m_Color * 1.3f : m_Color;
			if (p.y > -0.06f && glm::length(p - vec2(0.0f, -0.06f)) < 0.80f && p.y < 0.68f) return vec3(0.66f, 0.46f, 0.38f) * (1.1f - 0.35f * p.x);
			return vec3(-1.0f);
		});
	}

	void Draughts::Drink(const Brew& brew, float seconds)
	{
		if (brew.Fills()) std::erase_if(m_All, [&](const Draught& one) { return one.What != &brew && one.What->Fills(); });
		const auto same = std::find_if(m_All.begin(), m_All.end(), [&](const Draught& one) { return one.What == &brew; });
		if (same != m_All.end()) same->Left = std::max(same->Left, seconds);
		else m_All.push_back({ &brew, seconds });
	}

	void Draughts::Update(float dt)
	{
		std::erase_if(m_All, [dt](Draught& one) { return (one.Left -= dt) <= 0.0f; });
	}

	Boons Draughts::Sum() const
	{
		Boons sum;
		for (const Draught& one : m_All) sum += one.What->Worth();
		return sum;
	}

	std::string Draughts::Save() const
	{
		std::ostringstream out;
		for (const Draught& one : m_All) out << one.What->Key() << ' ' << one.Left << ' ';
		return out.str();
	}

	void Draughts::Load(const std::string& text, const ItemRegistry& items)
	{
		m_All.clear();
		std::istringstream in(text);
		std::string key;
		for (float left; in >> key >> left;)
			if (const auto* brew = dynamic_cast<const Brew*>(items.Find(key))) Drink(*brew, std::min(left, brew->Seconds()));
	}
}
