#include "Wing.h"
#include "Facts.h"

#include "Inventory.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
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

	std::vector<Pixel> Wing::Picture(const TileSet&, int size) const { return Sprites::Draw("wing", m_Color, size); }

	void Wing::Tell(const ItemStack& /*stack*/, Lines& out) const { out.push_back(m_Told); }
}
