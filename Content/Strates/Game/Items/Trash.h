#pragma once

#include "Inventory.h"

namespace Strates
{
	// Where one gets rid of a stack. The last one thrown can be taken back, until another one goes there.
	class Trash
	{
	public:
		const ItemStack& Last() const { return m_Last.At(0); }
		// False: there is nothing in that slot.
		bool Throw(Inventory& bag, int slot);
		// False: nothing to take, or no room for all of it; what does not fit stays.
		bool TakeBack(Inventory& bag);

	private:
		Inventory m_Last;
	};
}
