#include "Rune.h"
#include "Facts.h"

#include <algorithm>

#include "Tool.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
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
		for (int i = 0; i < bag.Slots(); ++i)
			if (const auto* rune = bag.At(i).Empty() ? nullptr : dynamic_cast<const Rune*>(bag.At(i).What); rune && rune->Fits(*bag.At(slot).What) && bag.At(slot).Set != rune && std::find(out.begin(), out.end(), rune) == out.end()) out.push_back(rune);
		return out;
	}

	std::vector<Pixel> Rune::Picture(const TileSet&, int size) const { return Sprites::Draw(Key(), m_Color, size); }

	void Rune::Tell(const ItemStack& /*stack*/, Lines& out) const { out.push_back(m_Told); }
}
