#include "Wing.h"

#include <cmath>

#include "Inventory.h"

namespace Strates
{
	using glm::vec2, glm::vec3;

	bool Wing::Use(UseContext& context) const
	{
		if (!context.Sail || !context.Bag) return false;
		if (context.Sail->What == this) { context.Told = "You already wear one"; return false; }
		const ItemStack before = *context.Sail;
		if (!before.Empty() && context.Bag->Add(*before.What, 1) > 0) return false;   // no room for the old one
		*context.Sail = { this, 1, 0 };
		context.Told = Name() + ": " + m_Told;
		return true;
	}

	std::vector<Pixel> Wing::Picture(const TileSet&, int size) const
	{
		return DrawPicture(size, [this](vec2 p)
		{
			// Two sails, and the ribs that stretch them.
			const float side = std::abs(p.x), top = -0.42f + 0.55f * side * side, edge = 0.34f - 0.50f * side + 0.10f * std::abs(std::sin(side * 9.4f));
			if (side < 0.05f && p.y > -0.50f && p.y < 0.55f) return vec3(0.72f, 0.54f, 0.46f);
			if (side < 0.98f && p.y > top && p.y < edge) return p.y < top + 0.09f || glm::fract(side * 3.0f) < 0.13f ? m_Color * 0.68f : m_Color * (1.10f - 0.25f * p.y);
			return vec3(-1.0f);
		});
	}
}
