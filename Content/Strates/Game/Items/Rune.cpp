#include "Rune.h"

#include <algorithm>
#include <cmath>

#include "Tool.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

	bool Rune::Use(UseContext& context) const
	{
		context.Told = Name() + ": " + m_Told + ". Set it at an Upgrade Stone";
		return false;
	}

	bool Rune::Set(Inventory& bag, int slot, const Rune& rune)
	{
		const ItemStack& stack = bag.At(slot);
		if (stack.Empty() || !rune.Fits(*stack.What) || stack.Set == &rune) return false;
		Inventory after = bag;
		if (after.Take(rune, 1) > 0) return false;
		if (stack.Set && after.Add(*stack.Set, 1) > 0) return false;   // no room for the old one
		after.Engrave(slot, &rune);
		bag = after;
		return true;
	}

	std::vector<const Rune*> Rune::For(const Inventory& bag, int slot)
	{
		std::vector<const Rune*> out;
		if (bag.At(slot).Empty()) return out;
		for (int i = 0; i < Inventory::kSlots; ++i)
			if (const auto* rune = bag.At(i).Empty() ? nullptr : dynamic_cast<const Rune*>(bag.At(i).What); rune && rune->Fits(*bag.At(slot).What) && bag.At(slot).Set != rune && std::find(out.begin(), out.end(), rune) == out.end()) out.push_back(rune);
		return out;
	}

	std::vector<Pixel> Rune::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// A flat stone, cut by three strokes that are its own: they follow from its colour.
			const vec2 q(p.x / 0.62f, p.y / 0.84f);
			const float edge = std::pow(std::abs(q.x), 2.6f) + std::pow(std::abs(q.y), 2.6f);
			if (edge > 1.0f) return vec3(-1.0f);
			const auto stroke = [&](vec2 a, vec2 b)
			{
				const vec2 d = b - a;
				return glm::length(p - a - d * glm::clamp(glm::dot(p - a, d) / glm::dot(d, d), 0.0f, 1.0f)) < 0.085f;
			};
			const vec2 high(0.30f * (m_Color.x - 0.5f), -0.52f), low(0.30f * (0.5f - m_Color.z), 0.52f);
			const float side = m_Color.y - 0.5f, arm = m_Color.x > m_Color.z ? 0.34f : -0.34f;
			if (stroke(high, low) || stroke({ 0.0f, 0.5f * side }, { arm, 0.5f * side - 0.30f }) || stroke({ 0.0f, 0.5f * side + 0.05f }, { -arm, 0.5f * side + 0.34f })) return m_Color * 1.1f;
			return vec3(0.40f, 0.35f, 0.47f) * (edge > 0.72f ? 0.78f : 1.12f - 0.18f * (p.y + 1.0f) * 0.5f);
		});
	}
}
