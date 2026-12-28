#include "Trinket.h"

#include <algorithm>
#include <cmath>

namespace Strates
{
	using glm::vec2, glm::vec3;

	Boons& Boons::operator+=(const Boons& other)
	{
		Leaps += other.Leaps;
		Climbs |= other.Climbs;
		Glides |= other.Glides;
		Soars |= other.Soars;
		Warding = 1.0f - (1.0f - Warding) * (1.0f - other.Warding);
		Mends += other.Mends;
		Slips |= other.Slips;
		Reach += other.Reach;
		Dig += other.Dig;
		Force += other.Force;
		Pace += other.Pace;
		Insulation = std::min(1.0f, Insulation + other.Insulation);
		Lungs = std::min(1.0f, Lungs + other.Lungs);
		Ballast = std::min(1.0f, Ballast + other.Ballast);
		Finds += other.Finds;
		Veins |= other.Veins;
		Blows += other.Blows;
		Aim += other.Aim;
		Spoils += other.Spoils;
		Fury += other.Fury;
		Pierce += other.Pierce;
		return *this;
	}

	Boons Trinket::Sum(const Set& worn)
	{
		Boons sum;
		for (const ItemStack& one : worn)
			if (const auto* trinket = dynamic_cast<const Trinket*>(one.What)) sum += trinket->Worth();
		return sum;
	}

	bool Trinket::Use(UseContext& context) const
	{
		if (!context.Trinkets || !context.Bag) return false;
		Set& worn = *context.Trinkets;
		for (const ItemStack& one : worn) if (one.What == this) { context.Told = "You already wear one"; return false; }
		auto place = std::find_if(worn.begin(), worn.end(), [](const ItemStack& one) { return one.Empty(); });
		if (place == worn.end())
		{
			if (context.Bag->Add(*worn.front().What, 1) > 0) return false;   // no room for the old one
			std::rotate(worn.begin(), worn.begin() + 1, worn.end());
			place = worn.end() - 1;
		}
		*place = { this, 1, 0 };
		context.Told = Name() + ": " + m_Told;
		return true;
	}

	std::vector<Pixel> Trinket::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A cord, and what hangs from it.
			const float cord = glm::length((p - vec2(0.0f, -0.42f)) / vec2(0.56f, 0.46f));
			const vec2 q = p - vec2(0.0f, 0.34f);
			const float light = 1.12f - 0.35f * q.y - 0.15f * q.x;
			float in = 2.0f;   // under 1: on it
			if (m_Shape == Shape::Bead) in = glm::length(q) / 0.46f;
			else if (m_Shape == Shape::Ring) { const float r = glm::length(q); in = r > 0.24f ? r / 0.50f : 2.0f; }
			else in = (std::abs(q.x) * 1.9f + std::max(0.0f, q.y) * 0.55f + std::max(0.0f, -q.y) * 1.3f) / 0.46f;
			if (m_Shape == Shape::Wing)   // two sails, and the ribs that stretch them
			{
				const float side = std::abs(p.x), top = -0.42f + 0.55f * side * side, edge = 0.34f - 0.50f * side + 0.10f * std::abs(std::sin(side * 9.4f));
				if (side < 0.05f && p.y > -0.50f && p.y < 0.55f) return vec3(0.72f, 0.54f, 0.46f);
				if (side < 0.98f && p.y > top && p.y < edge) return p.y < top + 0.09f || glm::fract(side * 3.0f) < 0.13f ? m_Color * 0.68f : m_Color * (1.10f - 0.25f * p.y);
				return vec3(-1.0f);
			}
			if (in < 1.0f)
			{
				if (m_Shape != Shape::Ring && glm::length(q - vec2(-0.12f, -0.12f)) < 0.11f) return glm::min(m_Color * 1.5f + 0.15f, vec3(1.0f));
				return m_Color * light * (glm::fract(in * 2.5f) < 0.2f ? 0.72f : 1.0f);   // in thin beds
			}
			if (cord < 1.0f && cord > 0.76f) return vec3(0.72f, 0.54f, 0.46f);
			return vec3(-1.0f);
		});
	}
}
