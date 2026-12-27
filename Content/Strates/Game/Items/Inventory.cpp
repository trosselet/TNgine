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
				if (pass == 1) stack = { &item, 0, 0 };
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

	int Inventory::Take(const Item& item, int count)
	{
		for (std::size_t i = m_Slots.size(); i-- > 0 && count > 0;)
		{
			ItemStack& stack = m_Slots[i];
			if (stack.What != &item) continue;
			const int taken = std::min(count, stack.Count);
			count -= taken;
			if ((stack.Count -= taken) <= 0) stack = {};
		}
		return count;
	}

	bool Inventory::WearOut(int slot)
	{
		ItemStack& stack = m_Slots[std::size_t(slot)];
		if (stack.Empty() || stack.What->Lifetime() == 0 || ++stack.Wear < stack.Lifetime()) return false;
		stack = {};
		return true;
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

	void Inventory::Hand(int slot, Inventory& to)
	{
		ItemStack& stack = m_Slots[std::size_t(slot)];
		if (stack.Empty()) return;
		if (stack.What->Lifetime() > 0)   // keeps its wear
		{
			for (ItemStack& other : to.m_Slots) if (other.Empty()) { std::swap(stack, other); return; }
			return;
		}
		if ((stack.Count = to.Add(*stack.What, stack.Count)) <= 0) stack = {};
	}

	bool Inventory::IsEmpty() const { return std::all_of(m_Slots.begin(), m_Slots.end(), [](const ItemStack& stack) { return stack.Empty(); }); }

	int Inventory::CountOf(const Item& item) const
	{
		int count = 0;
		for (const ItemStack& stack : m_Slots) if (stack.What == &item) count += stack.Count;
		return count;
	}

	std::string Inventory::Save() const
	{
		std::string text;
		for (const ItemStack& stack : m_Slots) text += (stack.Empty() ? std::string("-:0") : stack.What->Key() + ":" + std::to_string(stack.Count) + (stack.Wear > 0 || stack.Temper > 0 ? ":" + std::to_string(stack.Wear) : "") + (stack.Temper > 0 ? ":" + std::to_string(stack.Temper) : "")) + ";";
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
			if (!item || count <= 0) continue;
			const std::size_t second = part.find(':', colon + 1);
			const std::size_t third = second != std::string::npos ? part.find(':', second + 1) : std::string::npos;
			m_Slots[slot] = { item, std::min(count, item->MaxStack()), second != std::string::npos ? std::atoi(part.c_str() + second + 1) : 0, third != std::string::npos ? std::clamp(std::atoi(part.c_str() + third + 1), 0, 5) : 0 };
		}
	}
}
