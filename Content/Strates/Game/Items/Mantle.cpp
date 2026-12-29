#include "Mantle.h"
#include "Facts.h"

#include "Inventory.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
	bool Mantle::Use(UseContext& context) const
	{
		if (!context.Worn || !context.Bag || context.Worn->What == this) return false;
		const ItemStack before = *context.Worn;
		if (!before.Empty() && context.Bag->Add(*before.What, 1) > 0) return false;   // no room for the old one
		*context.Worn = { this, 1, 0 };
		return true;
	}

	std::vector<Pixel> Mantle::Picture(const TileSet&, int size) const { return Sprites::Draw("coat", m_Color, m_Hem, size); }

	std::vector<Pixel> Bell::Picture(const TileSet&, int size) const { return Sprites::DrawFor(Key(), "bell", glm::vec3(0.56f, 0.50f, 0.70f), size); }

	void Mantle::Tell(const ItemStack& /*stack*/, Lines& out) const
	{
		if (m_Warding > 0.0f) out.push_back("Blows hurt " + Facts::Percent(m_Warding) + " less");
		if (m_Insulation > 0.0f) out.push_back("Keeps " + Facts::Percent(m_Insulation) + " of the warmth in");
		if (m_Glides) out.push_back("Hold the jump to fall slowly");
	}
}
