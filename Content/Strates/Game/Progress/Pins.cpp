#include "Pins.h"

#include <algorithm>
#include <sstream>

namespace Strates
{
	bool Pins::Toggle(const glm::ivec2& at, float reach)
	{
		const auto far = [&](const Pin& pin) { return glm::length(glm::vec2(pin.At - at)); };
		const auto nearest = std::min_element(m_All.begin(), m_All.end(), [&](const Pin& a, const Pin& b) { return far(a) < far(b); });
		if (nearest != m_All.end() && far(*nearest) <= reach) { m_All.erase(nearest); return true; }
		if (m_All.size() >= kMost) return false;
		int color = 0;   // the first one that is free
		while (std::any_of(m_All.begin(), m_All.end(), [&](const Pin& pin) { return pin.Color == color; })) ++color;
		m_All.push_back({ at, color });
		return true;
	}

	std::string Pins::Save() const
	{
		std::ostringstream out;
		for (const Pin& pin : m_All) out << pin.At.x << ' ' << pin.At.y << ' ' << pin.Color << ' ';
		return out.str();
	}

	void Pins::Load(const std::string& text)
	{
		m_All.clear();
		std::istringstream in(text);
		for (Pin pin; m_All.size() < kMost && in >> pin.At.x >> pin.At.y >> pin.Color;) { pin.Color = std::clamp(pin.Color, 0, int(kMost) - 1); m_All.push_back(pin); }
	}
}
