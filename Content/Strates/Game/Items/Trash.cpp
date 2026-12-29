#include "Trash.h"

namespace Strates
{
	bool Trash::Throw(Inventory& bag, int slot)
	{
		if (slot < 0 || slot >= bag.Slots() || bag.At(slot).Empty()) return false;
		m_Last = Inventory();
		bag.Hand(slot, m_Last);
		return true;
	}

	bool Trash::TakeBack(Inventory& bag)
	{
		if (Last().Empty()) return false;
		m_Last.Hand(0, bag);
		return Last().Empty();
	}
}
