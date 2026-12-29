#pragma once

#include <array>
#include <string>

#include "Item.h"

namespace Strates
{
	class Rune;
	struct RunePower;

	struct ItemStack
	{
		const Item* What = nullptr;
		int Count = 0;
		int Wear = 0;   // blocks broken with it, for what has a lifetime; what it is set to, for a Brush
		int Temper = 0;   // times it was tempered (Tempering.h)
		const Rune* Set = nullptr;   // the rune in it (Rune.h)
		bool Empty() const { return !What || Count <= 0; }
		std::string Save() const;   // "key:count[:wear[:temper[:rune]]]"; "-:0" for none
		static ItemStack Load(const std::string& text, const ItemRegistry& items);
		int Lifetime() const;
		const RunePower& Runes() const;   // what its rune gives, nothing without one
		float Power() const { return 1.0f + 0.15f * float(Temper); }   // of its blows and of its work
	};

	// What someone carries: the belt (at hand) then the bag.
	class Inventory
	{
	public:
		static constexpr int kBelt = 8, kBag = 24, kSlots = kBelt + kBag, kMost = kSlots + 16;   // kMost: with the largest Backpack

		// How many slots there are, and to have that many: false, and nothing changes, when something is further.
		int Slots() const { return m_Room; }
		bool Widen(int slots);
		// From now on it takes one kind of thing at a time, and `bulk` stacks of it in each slot; 0: anything, as a bag
		// does. Nothing changes while it holds something.
		void Dedicate(int bulk) { if (bulk != m_Bulk && IsEmpty()) m_Bulk = bulk; }
		bool OneKind() const { return m_Bulk > 0; }
		bool Takes(const Item& item) const;   // were there room
		int Most(const Item& item) const { return item.MaxStack() * (m_Bulk > 0 ? m_Bulk : 1); }   // in a slot

		// Adds to the stacks already there, then to empty slots. Returns how many did not fit.
		int Add(const Item& item, int count);
		void TakeOne(int slot);
		// The whole of it, with its wear. False, and nothing changes, when it does not fit.
		bool Put(const ItemStack& stack);
		// Takes from any slot, the last ones first. Returns how many were missing.
		int Take(const Item& item, int count);
		// One more use of a tool. True when it just broke.
		bool WearOut(int slot);
		void Harden(int slot) { ItemStack& stack = m_Slots[std::size_t(slot)]; ++stack.Temper; stack.Wear = 0; }
		void Engrave(int slot, const Rune* rune) { m_Slots[std::size_t(slot)].Set = rune; }
		void Mark(int slot, int value) { m_Slots[std::size_t(slot)].Wear = value; }
		void Swap(int a, int b);
		// Hands a whole stack over; what does not fit stays.
		void Hand(int slot, Inventory& to);
		// From that slot on: like things in full stacks, one kind after the other, the empty slots last.
		void Tidy(int from = 0);
		// Hands over, from that slot on, whatever the other one holds some of already. Returns how many things went.
		int Match(Inventory& to, int from = 0);
		// Takes one of these in hand, from the belt or from the bag: false when there is none.
		bool Bring(const Item& item);
		void Grasp(int slot);   // the same, with what is in that slot
		// The hand is empty: more of the same comes from the bag, the tools that lasted longest first. False without any.
		bool Refill(const Item& item);
		bool IsEmpty() const;
		int CountOf(const Item& item) const;
		// The one that Take would take first: null when there is none.
		const ItemStack* Last(const Item& item) const;

		const ItemStack& At(int slot) const { return m_Slots[std::size_t(slot)]; }
		int Selected() const { return m_Selected; }
		void Select(int slot) { m_Selected = (slot % kBelt + kBelt) % kBelt; }
		const ItemStack& Held() const { return At(m_Selected); }

		std::string Save() const;                                       // "key:count[:wear[:temper]];..."
		void Load(const std::string& text, const ItemRegistry& items);  // unknown items are left out

	private:
		std::array<ItemStack, kMost> m_Slots;   // nothing from m_Room on
		int m_Room = kSlots;
		int m_Bulk = 0;                         // of a barrel
		int m_Selected = 0;
	};
}
