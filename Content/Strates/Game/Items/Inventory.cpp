#include "Inventory.h"

#include <algorithm>
#include <cstdlib>
#include <sstream>

namespace Strates
{
	int Inventory::Add(const Item& item, int count)
	{
		for (int pass = 0; pass < 2 && count > 0; ++pass)
			for (ItemStack& stack : m_Slots)
			{
				if (pass == 0 ? stack.What != &item || stack.Empty() : !stack.Empty()) continue;
				if (pass == 1) stack = { &item, 0 };
				const int moved = std::min(count, item.MaxStack() - stack.Count);
				stack.Count += moved;
				count -= moved;
				if (count == 0) break;
			}
		return count;
	}

	void Inventory::TakeOne(int slot)
	{
		ItemStack& stack = m_Slots[std::size_t(slot)];
		if (stack.Empty() || --stack.Count <= 0) stack = {};
	}

	void Inventory::Swap(int a, int b)
	{
		ItemStack& from = m_Slots[std::size_t(a)];
		ItemStack& to = m_Slots[std::size_t(b)];
		if (a != b && !from.Empty() && from.What == to.What)
		{
			const int moved = std::min(from.Count, to.What->MaxStack() - to.Count);
			to.Count += moved;
			if ((from.Count -= moved) <= 0) from = {};
		}
		else std::swap(from, to);
	}

	int Inventory::CountOf(const Item& item) const
	{
		int count = 0;
		for (const ItemStack& stack : m_Slots) if (stack.What == &item) count += stack.Count;
		return count;
	}

	std::string Inventory::Save() const
	{
		std::string text;
		for (const ItemStack& stack : m_Slots) text += (stack.Empty() ? std::string("-:0") : stack.What->Key() + ":" + std::to_string(stack.Count)) + ";";
		return text;
	}

	void Inventory::Load(const std::string& text, const ItemRegistry& items)
	{
		m_Slots = {};
		std::istringstream parts(text);
		std::size_t slot = 0;
		for (std::string part; slot < m_Slots.size() && std::getline(parts, part, ';'); ++slot)
		{
			const std::size_t colon = part.find(':');
			if (colon == std::string::npos) continue;
			const Item* item = items.Find(part.substr(0, colon));
			const int count = std::atoi(part.c_str() + colon + 1);
			if (item && count > 0) m_Slots[slot] = { item, std::min(count, item->MaxStack()) };
		}
	}
}
