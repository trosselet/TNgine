#include "Mantle.h"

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
}
