#include "Backpack.h"
#include "Facts.h"

#include "Inventory.h"

#include <Game/Render/Sprites.h>

namespace Strates
{
	bool Backpack::Change(ItemStack& worn, const Backpack* with, Inventory& bag)
	{
		const ItemStack before = worn;
		const int room = Inventory::kSlots + (with ? with->More() : 0);
		Inventory after = bag;
		if (!after.Widen(room)) return false;
		if (!before.Empty() && !after.Put(before)) return false;
		bag = after;
		worn = with ? ItemStack{ with, 1 } : ItemStack{};
		return true;
	}

	bool Backpack::Use(UseContext& context) const
	{
		if (!context.Pack || !context.Bag) return false;
		if (context.Pack->What == this) { context.Told = "You already wear one"; return false; }
		if (!Change(*context.Pack, this, *context.Bag)) { context.Told = "Empty the last rows of the bag first"; return false; }
		context.Told = Name() + ": " + Told();
		return true;
	}

	std::vector<Pixel> Backpack::Picture(const TileSet&, int size) const { return Sprites::Draw("backpack", m_Color, size); }

	void Backpack::Tell(const ItemStack& /*stack*/, Lines& out) const { out.push_back(Told()); }
}
