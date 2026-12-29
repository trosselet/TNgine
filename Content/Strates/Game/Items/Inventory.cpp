#include "Inventory.h"
#include "Rune.h"

#include <algorithm>
#include <cstdlib>
#include <span>
#include <sstream>

namespace Strates
{
	bool Inventory::Widen(int slots)
	{
		slots = std::clamp(slots, kSlots, kMost);
		for (int slot = slots; slot < m_Room; ++slot) if (!At(slot).Empty()) return false;
		m_Room = slots;
		return true;
	}

	bool Inventory::Takes(const Item& item) const
	{
		if (m_Bulk == 0) return true;
		if (item.MaxStack() <= 1) return false;
		for (const ItemStack& stack : m_Slots) if (!stack.Empty()) return stack.What == &item;
		return true;
	}

	int Inventory::Add(const Item& item, int count)
	{
		if (!Takes(item)) return count;
		for (int pass = 0; pass < 2 && count > 0; ++pass)
			for (ItemStack& stack : std::span(m_Slots.data(), std::size_t(m_Room)))
			{
				if (pass == 0 ? stack.What != &item || stack.Empty() : !stack.Empty()) continue;
				if (pass == 1) stack = { &item, 0, 0 };
				const int moved = std::min(count, Most(item) - stack.Count);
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
			const int moved = std::max(0, std::min(from.Count, Most(*to.What) - to.Count));
			to.Count += moved;
			if ((from.Count -= moved) <= 0) from = {};
		}
		else std::swap(from, to);
	}

	void Inventory::Hand(int slot, Inventory& to)
	{
		ItemStack& stack = m_Slots[std::size_t(slot)];
		if (stack.Empty() || !to.Takes(*stack.What)) return;
		if (stack.What->Lifetime() > 0)   // keeps its wear
		{
			for (ItemStack& other : std::span(to.m_Slots.data(), std::size_t(to.m_Room))) if (other.Empty()) { std::swap(stack, other); return; }
			return;
		}
		if ((stack.Count = to.Add(*stack.What, stack.Count)) <= 0) stack = {};
	}

	namespace
	{
		// Nothing tells it from another of its kind.
		bool Plain(const ItemStack& stack) { return stack.Lifetime() == 0 && stack.Wear == 0 && stack.Temper == 0 && !stack.Set; }
	}

	void Inventory::Tidy(int from)
	{
		const auto first = m_Slots.begin() + from, last = m_Slots.begin() + m_Room;
		for (auto to = first; to != last; ++to)
			for (auto stack = to + 1; stack != last && !to->Empty(); ++stack)
			{
				if (stack->Empty() || stack->What != to->What || !Plain(*stack) || !Plain(*to)) continue;
				const int moved = std::max(0, std::min(stack->Count, Most(*to->What) - to->Count));
				to->Count += moved;
				if ((stack->Count -= moved) <= 0) *stack = {};
			}
		std::stable_sort(first, last, [](const ItemStack& a, const ItemStack& b)
		{
			if (a.Empty() || b.Empty()) return !a.Empty() && b.Empty();
			return a.What != b.What ? a.What->Id() < b.What->Id() : a.Count > b.Count;
		});
	}

	int Inventory::Match(Inventory& to, int from)
	{
		int gone = 0;
		for (int slot = from; slot < m_Room; ++slot)
		{
			const ItemStack before = At(slot);
			if (before.Empty() || !Plain(before) || to.CountOf(*before.What) == 0) continue;
			Hand(slot, to);
			gone += before.Count - At(slot).Count;
		}
		return gone;
	}

	bool Inventory::Bring(const Item& item)
	{
		const auto has = [&](int slot) { return !At(slot).Empty() && At(slot).What == &item; };
		if (has(m_Selected)) return true;
		for (int slot = 0; slot < kBelt; ++slot) if (has(slot)) { m_Selected = slot; return true; }
		for (int slot = kBelt; slot < m_Room; ++slot)
		{
			if (!has(slot)) continue;
			// An empty place of the belt first; else what is in hand goes where that was.
			for (int i = 0; i < kBelt && !Held().Empty(); ++i) if (At(i).Empty()) m_Selected = i;
			std::swap(m_Slots[std::size_t(m_Selected)], m_Slots[std::size_t(slot)]);
			return true;
		}
		return false;
	}

	bool Inventory::Refill(const Item& item)
	{
		if (!Held().Empty()) return false;
		int best = -1;
		for (int slot = kBelt; slot < m_Room; ++slot)   // what is on the belt was put there on purpose
			if (!At(slot).Empty() && At(slot).What == &item && (best < 0 || At(slot).Wear > At(best).Wear)) best = slot;
		if (best < 0) return false;
		std::swap(m_Slots[std::size_t(m_Selected)], m_Slots[std::size_t(best)]);
		return true;
	}

	bool Inventory::IsEmpty() const { return std::all_of(m_Slots.begin(), m_Slots.end(), [](const ItemStack& stack) { return stack.Empty(); }); }

	int Inventory::CountOf(const Item& item) const
	{
		int count = 0;
		for (const ItemStack& stack : m_Slots) if (stack.What == &item) count += stack.Count;
		return count;
	}

	bool Inventory::Put(const ItemStack& stack)
	{
		if (stack.Empty()) return true;
		if (!Takes(*stack.What)) return false;
		if (stack.What->Lifetime() > 0)
		{
			for (ItemStack& slot : std::span(m_Slots.data(), std::size_t(m_Room))) if (slot.Empty()) { slot = stack; return true; }
			return false;
		}
		Inventory after = *this;
		if (after.Add(*stack.What, stack.Count) > 0) return false;
		*this = after;
		return true;
	}

	std::string ItemStack::Save() const
	{
		if (Empty()) return "-:0";
		std::string text = What->Key() + ":" + std::to_string(Count);
		if (Wear > 0 || Temper > 0 || Set) text += ":" + std::to_string(Wear);
		if (Temper > 0 || Set) text += ":" + std::to_string(Temper);
		if (Set) text += ":" + Set->Key();
		return text;
	}

	ItemStack ItemStack::Load(const std::string& text, const ItemRegistry& items)
	{
		std::istringstream in(text);
		std::string key, count, wear, temper, rune;
		std::getline(in, key, ':');
		std::getline(in, count, ':');
		std::getline(in, wear, ':');
		std::getline(in, temper, ':');
		std::getline(in, rune, ':');
		const Item* item = items.Find(key);
		const int many = std::atoi(count.c_str());
		if (!item || many <= 0) return {};
		return { item, std::min(many, item->MaxStack()), std::max(0, std::atoi(wear.c_str())), std::clamp(std::atoi(temper.c_str()), 0, 5), rune.empty() ? nullptr : dynamic_cast<const Rune*>(items.Find(rune)) };
	}

	int ItemStack::Lifetime() const { return What ? int(float(What->Lifetime() * (4 + Temper) / 4) * (1.0f + Runes().Lasts)) : 0; }

	const RunePower& ItemStack::Runes() const
	{
		static const RunePower none;
		return Set ? Set->Power() : none;
	}

	const ItemStack* Inventory::Last(const Item& item) const
	{
		for (std::size_t i = m_Slots.size(); i-- > 0;) if (!m_Slots[i].Empty() && m_Slots[i].What == &item) return &m_Slots[i];
		return nullptr;
	}

	std::string Inventory::Save() const
	{
		if (m_Bulk > 0)   // "=bulk;key:count", however many there are
		{
			const auto first = std::find_if(m_Slots.begin(), m_Slots.end(), [](const ItemStack& stack) { return !stack.Empty(); });
			return "=" + std::to_string(m_Bulk) + ";" + (first == m_Slots.end() ? std::string() : first->What->Key() + ":" + std::to_string(CountOf(*first->What)));
		}
		std::string text;
		for (int slot = 0; slot < m_Room; ++slot) text += At(slot).Save() + ";";
		return text;
	}

	void Inventory::Load(const std::string& text, const ItemRegistry& items)
	{
		m_Slots = {};
		m_Bulk = 0;
		std::istringstream parts(text);
		if (!text.empty() && text[0] == '=')
		{
			std::string bulk, key, count;
			std::getline(parts, bulk, ';');
			std::getline(parts, key, ':');
			std::getline(parts, count);
			m_Bulk = std::clamp(std::atoi(bulk.c_str() + 1), 1, 64);
			m_Room = kSlots;
			if (const Item* item = items.Find(key)) Add(*item, std::max(0, std::atoi(count.c_str())));
			return;
		}
		std::size_t slot = 0;
		for (std::string part; slot < m_Slots.size() && std::getline(parts, part, ';'); ++slot) m_Slots[slot] = ItemStack::Load(part, items);
		// As many rows as it takes, until what is worn says how many there are.
		m_Room = kSlots;
		for (int last = kSlots; last < kMost; ++last) if (!At(last).Empty()) m_Room = (last / kBelt + 1) * kBelt;
	}
}
